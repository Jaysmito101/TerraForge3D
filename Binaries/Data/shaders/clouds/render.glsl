#version 430 core

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(binding = 0, rgba16f) writeonly uniform image2D u_Output;
layout(binding = 1, r32f) writeonly uniform image2D u_OutputDistance;

uniform sampler2D u_SceneDepth;
uniform mat4 u_InverseProjectionView;
uniform vec3 u_CameraPosition;
uniform vec3 u_ToSun;
uniform vec3 u_SunIrradiance;
uniform samplerCube u_IrradianceMap;
uniform float u_SkyLightIntensity;

#include "common/math.glsl"
#include "common/hash.glsl"
#include "common/cloud_volume.glsl"
#include "common/atmosphere.glsl"

const int VIEW_STEPS                = 64;
const int SUN_STEPS                 = 6;
const float TERRAIN_SHADOW_SOFTNESS = 0.012;

float HenyeyGreenstein(float cosine, float g)
{
    return (1.0 - g * g) / (4.0 * TF3D_PI * pow(1.0 + g * g - 2.0 * g * cosine, 1.5));
}

float SunOpticalDepth(vec3 position)
{
    float stepLength   = (u_CloudTop - u_CloudBottom) * 0.045;
    float travelled    = 0.0;
    float opticalDepth = 0.0;
    for (int index = 0; index < SUN_STEPS; ++index) {
        opticalDepth += TF3D_CloudDensity(position + u_ToSun * (travelled + 0.5 * stepLength), index < 2) * stepLength;
        travelled += stepLength;
        stepLength *= 1.7;
    }
    return opticalDepth;
}

float TerrainSunlight(vec3 position)
{
    float shadowHeight = TF3D_CloudTerrain(position).g;
    float softness     = TERRAIN_SHADOW_SOFTNESS * u_CloudTerrainSize;
    return smoothstep(shadowHeight - softness, shadowHeight + softness, position.y);
}

void main()
{
    ivec2 coordinate = ivec2(gl_GlobalInvocationID.xy);
    ivec2 size       = imageSize(u_Output);
    if (any(greaterThanEqual(coordinate, size)))
        return;

    ivec2 depthSize = textureSize(u_SceneDepth, 0);
    float nearest   = 1.0;
    float farthest  = 0.0;
    for (int index = 0; index < 4; ++index) {
        ivec2 pixel = min(coordinate * 2 + ivec2(index & 1, index >> 1), depthSize - 1);
        float value = texelFetch(u_SceneDepth, pixel, 0).r;
        nearest     = min(nearest, value);
        farthest    = max(farthest, value);
    }
    float depth = ((coordinate.x + coordinate.y) & 1) == 0 ? nearest : farthest;

    vec2 uv             = (vec2(coordinate) + 0.5) / vec2(size);
    vec3 origin         = tf3d_unproject(u_InverseProjectionView, uv, 0.0);
    vec3 direction      = normalize(tf3d_unproject(u_InverseProjectionView, uv, 1.0) - origin);
    float sceneDistance = depth >= 1.0 ? 1e6 : length(tf3d_unproject(u_InverseProjectionView, uv, depth) - origin);
    imageStore(u_OutputDistance, coordinate, vec4(sceneDistance));

    vec3 minimum          = vec3(-u_CloudExtent, u_CloudBottom, -u_CloudExtent);
    vec3 maximum          = vec3(u_CloudExtent, u_CloudTop, u_CloudExtent);
    vec3 inverseDirection = 1.0 / mix(direction, vec3(1e-6), lessThan(abs(direction), vec3(1e-6)));
    vec3 toMinimum        = (minimum - origin) * inverseDirection;
    vec3 toMaximum        = (maximum - origin) * inverseDirection;
    vec3 entry            = min(toMinimum, toMaximum);
    vec3 exitPoint        = max(toMinimum, toMaximum);
    float start           = max(max(entry.x, max(entry.y, entry.z)), 0.0);
    float end             = min(min(exitPoint.x, min(exitPoint.y, exitPoint.z)), sceneDistance);
    if (end <= start) {
        imageStore(u_Output, coordinate, vec4(0.0, 0.0, 0.0, 1.0));
        return;
    }

    float stepLength = (end - start) / float(VIEW_STEPS);
    float jitter     = tf3d_interleaved_gradient_noise(coordinate);
    float cosine     = dot(direction, u_ToSun);
    vec3 skyAbove    = textureLod(u_IrradianceMap, vec3(0.0, 1.0, 0.0), 0.0).rgb * u_SkyLightIntensity / TF3D_PI;
    vec3 skyAround   = textureLod(u_IrradianceMap, normalize(vec3(-direction.x, 0.15, -direction.z)), 0.0).rgb * u_SkyLightIntensity / TF3D_PI;

    vec3 light             = vec3(0.0);
    float transmittance    = 1.0;
    float weightedDistance = 0.0;
    float weightSum        = 0.0;
    for (int index = 0; index < VIEW_STEPS && transmittance > 0.01; ++index) {
        float rayDistance = start + (float(index) + jitter) * stepLength;
        vec3 position     = origin + direction * rayDistance;
        float extinction  = TF3D_CloudDensity(position, true);
        if (extinction <= 0.0)
            continue;

        float sunDepth   = SunOpticalDepth(position);
        float sunScatter = 0.0;
        float strength   = 1.0;
        for (int octave = 0; octave < 4; ++octave) {
            float phase = mix(HenyeyGreenstein(cosine, 0.7 * strength), HenyeyGreenstein(cosine, -0.25 * strength), 0.4);
            sunScatter += strength * phase * exp(-sunDepth * strength);
            strength *= 0.5;
        }
        sunScatter *= TerrainSunlight(position);
        float height = clamp((position.y - u_CloudBottom) / (u_CloudTop - u_CloudBottom), 0.0, 1.0);
        vec3 source  = u_SunIrradiance * sunScatter * 1.7 + mix(skyAround * 0.45, skyAbove, height);

        float stepTransmittance = exp(-extinction * stepLength);
        float weight            = transmittance * (1.0 - stepTransmittance);
        light += source * weight;
        weightedDistance += rayDistance * weight;
        weightSum += weight;
        transmittance *= stepTransmittance;
    }

    if (weightSum > 0.0) {
        vec3 position = origin + direction * (weightedDistance / weightSum);
        light         = TF3D_ApplyAtmosphere(light / weightSum, u_CameraPosition, position) * weightSum;
    }
    imageStore(u_Output, coordinate, vec4(light, transmittance));
}
