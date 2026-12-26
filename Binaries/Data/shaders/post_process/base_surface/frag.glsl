#version 430 core

layout(location = 0) out vec4 FragColor;

uniform mat4 u_InverseProjectionView;
uniform mat4 u_ProjectionView;
uniform vec3 u_CameraPosition;
uniform vec2 u_ViewportResolution;
uniform vec3 u_Color;
uniform sampler2D u_TerrainPlanarShadow;
uniform bool u_HasTerrainPlanarShadow;
uniform float u_PlanarShadowSoftness;
uniform vec2 u_PlanarShadowMinimumXZ;
uniform vec2 u_PlanarShadowWorldSize;
uniform bool u_EnableSkyLight;
uniform samplerCube u_IrradianceMap;
uniform float u_SkyLightIntensity;
uniform vec3 u_SunDirection;
uniform vec3 u_SunColor;
uniform float u_SunIntensity;
uniform float u_BlockHalfExtent;
uniform float u_BlockHeight;
uniform bool u_DisplayReferred;

#include "common/math.glsl"
#include "common/atmosphere.glsl"
#include "common/tonemapping.glsl"

float SampleContactVisibility(vec2 worldXZ)
{
    vec2 outside       = max(abs(worldXZ) - vec2(u_BlockHalfExtent), vec2(0.0));
    float wallDistance = length(outside);
    float occlusion    = 0.5 * (1.0 - wallDistance / sqrt(wallDistance * wallDistance + u_BlockHeight * u_BlockHeight));
    float cornerFade   = 1.0 - 0.5 * min(outside.x, outside.y) / max(max(outside.x, outside.y), 0.0001);
    return 1.0 - occlusion * cornerFade;
}

float SampleTerrainPlanarShadowAtUv(vec2 shadowUv)
{
    if (any(lessThan(shadowUv, vec2(0.0))) || any(greaterThan(shadowUv, vec2(1.0))))
        return 1.0;
    return textureLod(u_TerrainPlanarShadow, shadowUv, 0.0).r;
}

float SampleTerrainPlanarShadow(vec3 worldPosition)
{
    if (!u_HasTerrainPlanarShadow)
        return 1.0;
    vec2 shadowUv = (worldPosition.xz - u_PlanarShadowMinimumXZ) / u_PlanarShadowWorldSize;
    if (any(lessThan(shadowUv, vec2(0.0))) || any(greaterThan(shadowUv, vec2(1.0))))
        return 1.0;

    float softness = max(u_PlanarShadowSoftness, 0.0);
    if (softness <= 0.001)
        return SampleTerrainPlanarShadowAtUv(shadowUv);

    vec2 texelSize              = 1.0 / vec2(textureSize(u_TerrainPlanarShadow, 0));
    const vec2 sampleOffsets[9] = vec2[](
        vec2(-1.0, -1.0), vec2(0.0, -1.0), vec2(1.0, -1.0),
        vec2(-1.0, 0.0), vec2(0.0, 0.0), vec2(1.0, 0.0),
        vec2(-1.0, 1.0), vec2(0.0, 1.0), vec2(1.0, 1.0));
    const float sampleWeights[9] = float[](1.0, 2.0, 1.0, 2.0, 4.0, 2.0, 1.0, 2.0, 1.0);

    float visibility = 0.0;
    float weightSum  = 0.0;
    for (int sampleIndex = 0; sampleIndex < 9; ++sampleIndex) {
        float weight = sampleWeights[sampleIndex];
        visibility += SampleTerrainPlanarShadowAtUv(
                          shadowUv + sampleOffsets[sampleIndex] * texelSize * softness) *
                      weight;
        weightSum += weight;
    }
    return visibility / weightSum;
}

void main()
{
    vec2 screenUv  = gl_FragCoord.xy / u_ViewportResolution;
    vec3 nearPoint = tf3d_unproject(u_InverseProjectionView, screenUv, 0.0);
    vec3 farPoint  = tf3d_unproject(u_InverseProjectionView, screenUv, 1.0);

    vec3 rayOrigin    = u_CameraPosition;
    vec3 rayDirection = normalize(farPoint - nearPoint);
    if (abs(rayDirection.y) < 0.000001)
        discard;

    float distanceToSurface = -rayOrigin.y / rayDirection.y;
    if (distanceToSurface <= 0.0)
        discard;

    vec3 surfacePosition   = rayOrigin + rayDirection * distanceToSurface;
    vec4 projectedPosition = u_ProjectionView * vec4(surfacePosition, 1.0);
    float depth            = projectedPosition.z / projectedPosition.w * 0.5 + 0.5;
    if (depth < 0.0 || depth > 1.0)
        discard;

    gl_FragDepth            = depth;
    float terrainVisibility = SampleTerrainPlanarShadow(surfacePosition);
    vec3 lightDirection     = normalize(-u_SunDirection);
    float nDotL             = max(lightDirection.y, 0.0);
    vec3 openSun            = u_SunColor * u_SunIntensity * nDotL;
    vec3 openSky            = u_EnableSkyLight
                                  ? textureLod(u_IrradianceMap, vec3(0.0, 1.0, 0.0), 0.0).rgb * u_SkyLightIntensity
                                  : vec3(0.0);
    vec3 lighting           = openSun * terrainVisibility * TF3D_CloudShadow(surfacePosition) +
                    openSky * SampleContactVisibility(surfacePosition.xz);
    vec3 color = u_StudioBackdrop
                     ? u_StudioColor * lighting / max(openSun + openSky, vec3(1e-5))
                     : u_Color * lighting * TF3D_INV_PI;
    color      = TF3D_ApplyAtmosphere(color, u_CameraPosition, surfacePosition);
    FragColor  = vec4(u_DisplayReferred ? TF3D_SceneToDisplay(color) : color, 1.0);
}
