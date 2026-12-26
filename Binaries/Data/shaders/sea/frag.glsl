#version 430 core

out vec4 FragColor;

uniform sampler2D u_Waves;
uniform sampler2D u_HeightPyramid;
uniform int u_PyramidLevels;
uniform sampler2D u_SceneColor;
uniform sampler2D u_SceneDepth;
uniform sampler2D u_TerrainSelfShadow;
uniform sampler2D u_SeaShadow;
uniform sampler2D u_ShoreDistance;
uniform bool u_HasTerrainSelfShadow;
uniform samplerCube u_SpecularMap;
uniform samplerCube u_IrradianceMap;

uniform mat4 u_ProjectionView;
uniform mat4 u_InverseProjectionView;
uniform vec3 u_CameraPosition;
uniform vec2 u_ViewportResolution;

uniform vec2 u_TerrainMinimumXZ;
uniform vec2 u_TerrainWorldSize;
uniform float u_TerrainHeightOffset;
uniform vec3 u_TerrainAlbedo;
uniform float u_SeaWorldHeight;
uniform float u_Time;

uniform float u_WaveHeight;
uniform float u_WaveLength;
uniform float u_WindDirection;
uniform float u_WaveSpeed;

uniform vec3 u_ShallowColor;
uniform vec3 u_DeepColor;
uniform float u_DepthScale;
uniform float u_DetailStrength;

uniform float u_ReflectionStrength;
uniform float u_RefractionStrength;
uniform float u_SpecularIntensity;
uniform float u_ScatterStrength;
uniform float u_CausticStrength;

uniform float u_FoamIntensity;
uniform float u_ShorefoamWidth;
uniform vec3 u_FoamColor;

uniform bool u_EnableSkyLight;
uniform float u_SkyLightIntensity;
uniform vec3 u_SunDirection;
uniform vec3 u_SunColor;
uniform float u_SunIntensity;
uniform float u_SunAngularRadius;

#include "common/math.glsl"
#include "common/hash.glsl"
#include "common/heightfield_pyramid_sampling.glsl"
#include "common/atmosphere.glsl"

const float AIR_TO_WATER   = 1.0 / 1.333;
const float WAVES_PER_TILE = 5.0;

struct Surface {
    float height;
    vec2 slope;
    float variance;
};

vec2 WorldToTerrainUv(vec2 worldXZ)
{
    vec2 uv = (worldXZ - u_TerrainMinimumXZ) / u_TerrainWorldSize;
    return vec2(uv.x, 1.0 - uv.y);
}

float BedHeight(vec2 worldXZ)
{
    return TF3D_SamplePyramidChannel(u_HeightPyramid, WorldToTerrainUv(worldXZ), 0, 2) + u_TerrainHeightOffset;
}

float ValueNoise(vec2 position)
{
    ivec2 cell = ivec2(floor(position));
    vec2 blend = smoothstep(0.0, 1.0, fract(position));
    vec4 corners;
    for (int index = 0; index < 4; ++index)
        corners[index] = tf3d_hash_to_unit(tf3d_hash(uvec2(cell + ivec2(index & 1, index >> 1))));
    return mix(mix(corners.x, corners.y, blend.x), mix(corners.z, corners.w, blend.x), blend.y);
}

float WaveTileSize()
{
    return max(u_WaveLength, 0.001) * u_TerrainWorldSize.x * WAVES_PER_TILE;
}

float WaveSteepness(vec2 worldXZ, float depth)
{
    float patches = ValueNoise(worldXZ / u_TerrainWorldSize.x * 5.0 + u_Time * 0.01) * 0.6 +
                    ValueNoise(worldXZ / u_TerrainWorldSize.x * 13.0 - u_Time * 0.013) * 0.4;
    float shoaling = smoothstep(0.0, WaveTileSize() * 0.12, depth);
    return u_WaveHeight * 0.3 * mix(0.55, 1.3, patches) * mix(0.25, 1.0, shoaling);
}

Surface SampleWaves(vec2 worldXZ, vec2 footprintX, vec2 footprintY, float steepness)
{
    float wind            = radians(u_WindDirection);
    mat2 mainRotation     = tf3d_rotation(-wind);
    mat2 detailRotation   = tf3d_rotation(-wind - 0.7);
    float mainScale       = 1.0 / WaveTileSize();
    float detailScale     = mainScale * 3.83;
    float detailSteepness = steepness * u_DetailStrength;

    vec4 mainWaves   = textureGrad(u_Waves, mainRotation * worldXZ * mainScale,
                                   mainRotation * footprintX * mainScale, mainRotation * footprintY * mainScale);
    vec4 detailWaves = textureGrad(u_Waves, detailRotation * worldXZ * detailScale + 0.37,
                                   detailRotation * footprintX * detailScale, detailRotation * footprintY * detailScale);

    Surface surface;
    surface.height = mainWaves.x * steepness / mainScale + detailWaves.x * detailSteepness / detailScale;
    surface.slope  = transpose(mainRotation) * mainWaves.yz * steepness +
                    transpose(detailRotation) * detailWaves.yz * detailSteepness;
    surface.variance = max(mainWaves.w - dot(mainWaves.yz, mainWaves.yz), 0.0) * steepness * steepness +
                       max(detailWaves.w - dot(detailWaves.yz, detailWaves.yz), 0.0) * detailSteepness * detailSteepness;
    return surface;
}

vec3 WaterExtinction()
{
    vec3 tint = u_ShallowColor / max(max(u_ShallowColor.r, max(u_ShallowColor.g, u_ShallowColor.b)), 0.0001);
    return (vec3(0.5) - log(clamp(tint * 0.95, vec3(0.012), vec3(0.95)))) / max(u_DepthScale, 0.001);
}

vec3 SkyIrradiance(vec3 normal)
{
    return u_EnableSkyLight ? textureLod(u_IrradianceMap, normal, 0.0).rgb * u_SkyLightIntensity : vec3(0.0);
}

vec3 ReflectScene(vec3 position, vec3 direction, float roughness, float fresnel)
{
    direction         = normalize(vec3(direction.x, max(direction.y, 0.01), direction.z));
    float maximumLod  = max(float(textureQueryLevels(u_SpecularMap) - 1), 0.0);
    vec3 sky          = u_EnableSkyLight ? textureLod(u_SpecularMap, direction, roughness * maximumLod).rgb * u_SkyLightIntensity : vec3(0.0);
    float traceWeight = smoothstep(0.05, 0.12, fresnel);
    if (traceWeight <= 0.0)
        return sky;

    const int STEPS = 18;
    float size      = u_TerrainWorldSize.x;
    float travelled = size * 0.004;
    float hit       = 0.0;
    vec2 hitUv      = vec2(0.0);
    float texel     = size / float(textureSize(u_HeightPyramid, 0).x);
    for (int index = 0; index < STEPS && hit < 0.98; ++index) {
        float stepLength    = travelled * 0.32;
        vec3 samplePosition = position + direction * travelled;
        vec2 uv             = WorldToTerrainUv(samplePosition.xz);
        if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0))))
            break;
        int level     = clamp(int(log2(max(stepLength * 0.3 / texel, 1.0))), 0, u_PyramidLevels - 1);
        float terrain = TF3D_SamplePyramidChannel(u_HeightPyramid, uv, level, 2) + u_TerrainHeightOffset;
        float cover   = smoothstep(-0.12, 0.12, (terrain - samplePosition.y) / max(stepLength, 1e-5));
        if (cover > hit) {
            hit   = cover;
            hitUv = uv;
        }
        travelled += stepLength;
    }
    if (hit <= 0.0)
        return sky;

    vec3 normal   = TF3D_SamplePyramidTerrainNormal(u_HeightPyramid, hitUv, u_TerrainWorldSize);
    float shadow  = u_HasTerrainSelfShadow ? textureLod(u_TerrainSelfShadow, hitUv, 0.0).r : 1.0;
    vec3 lighting = u_SunColor * u_SunIntensity * max(dot(normal, normalize(-u_SunDirection)), 0.0) * shadow + SkyIrradiance(normal) * 0.7;
    return mix(sky, u_TerrainAlbedo * TF3D_INV_PI * lighting, hit * traceWeight);
}

float Caustics(vec3 bed, float depth, float steepness, float footprint)
{
    vec3 sunInWater = refract(normalize(u_SunDirection), vec3(0.0, 1.0, 0.0), AIR_TO_WATER);
    vec2 entry      = bed.xz - sunInWater.xz / min(sunInWater.y, -0.2) * -depth;
    float tile      = WaveTileSize();
    float offset    = tile / 110.0;
    vec2 filterSize = vec2(max(footprint, offset * 0.7), 0.0);
    Surface left    = SampleWaves(entry - vec2(offset, 0.0), filterSize, filterSize.yx, steepness);
    Surface right   = SampleWaves(entry + vec2(offset, 0.0), filterSize, filterSize.yx, steepness);
    Surface back    = SampleWaves(entry - vec2(0.0, offset), filterSize, filterSize.yx, steepness);
    Surface front   = SampleWaves(entry + vec2(0.0, offset), filterSize, filterSize.yx, steepness);

    float bend = 0.25 * min(depth, tile * 0.09) / (2.0 * offset);
    vec2 dx    = vec2(1.0, 0.0) - (right.slope - left.slope) * bend;
    vec2 dz    = vec2(0.0, 1.0) - (front.slope - back.slope) * bend;
    float area = abs(dx.x * dz.y - dx.y * dz.x);
    return clamp(1.0 / max(area, 0.2), 0.5, 3.5);
}

float FoamPattern(vec2 position, float coverage, float footprint)
{
    vec2 drift      = vec2(u_Time * 0.05, -u_Time * 0.035);
    vec2 warp       = vec2(ValueNoise(position * 1.7 + drift), ValueNoise(position * 1.7 - drift + 19.0)) - 0.5;
    float lace      = 1.0;
    float amplitude = 0.55;
    for (int octave = 0; octave < 4; ++octave) {
        vec2 samplePosition = position + warp * 1.3 + drift * float(octave);
        lace -= amplitude * abs(ValueNoise(samplePosition) * 2.0 - 1.0);
        position = mat2(1.6, 1.2, -1.2, 1.6) * position + 7.3;
        amplitude *= 0.55;
    }
    float pattern = smoothstep(1.0 - coverage, 1.0 - coverage + 0.3, lace);
    return mix(pattern, coverage * 0.6, smoothstep(0.3, 1.5, footprint));
}

void main()
{
    vec2 pixel        = 1.0 / u_ViewportResolution;
    vec2 screenUv     = gl_FragCoord.xy * pixel;
    vec3 origin       = tf3d_unproject(u_InverseProjectionView, screenUv, 0.0);
    vec3 rayDirection = normalize(tf3d_unproject(u_InverseProjectionView, screenUv, 1.0) - origin);

    vec2 minimumXZ     = u_TerrainMinimumXZ;
    vec2 maximumXZ     = u_TerrainMinimumXZ + u_TerrainWorldSize;
    vec2 safeDirection = mix(rayDirection.xz, vec2(1e-6), lessThan(abs(rayDirection.xz), vec2(1e-6)));
    vec2 toMinimum     = (minimumXZ - origin.xz) / safeDirection;
    vec2 toMaximum     = (maximumXZ - origin.xz) / safeDirection;
    vec2 entries       = min(toMinimum, toMaximum);
    float boxEntry     = max(max(entries.x, entries.y), 0.0);
    float boxExit      = min(max(toMinimum.x, toMaximum.x), max(toMinimum.y, toMaximum.y));
    if (boxExit <= boxEntry)
        discard;

    vec3 entryPosition = origin + rayDirection * boxEntry;
    bool side          = entryPosition.y < u_SeaWorldHeight;
    if (side && boxEntry <= 0.0)
        discard;
    float surfaceDistance = side ? boxEntry : (u_SeaWorldHeight - origin.y) / min(rayDirection.y, -1e-6);
    if (!side && (rayDirection.y >= -1e-6 || surfaceDistance > boxExit))
        discard;

    vec3 position = origin + rayDirection * surfaceDistance;
    float depth   = u_SeaWorldHeight - BedHeight(position.xz);
    if (side ? position.y < u_SeaWorldHeight - depth : depth <= 0.0)
        discard;

    vec4 clip    = u_ProjectionView * vec4(position, 1.0);
    gl_FragDepth = clamp(clip.z / clip.w * 0.5 + 0.5, 0.0, 1.0);

    vec3 rayX       = normalize(tf3d_unproject(u_InverseProjectionView, screenUv + vec2(pixel.x, 0.0), 1.0) - tf3d_unproject(u_InverseProjectionView, screenUv + vec2(pixel.x, 0.0), 0.0));
    vec3 rayY       = normalize(tf3d_unproject(u_InverseProjectionView, screenUv + vec2(0.0, pixel.y), 1.0) - tf3d_unproject(u_InverseProjectionView, screenUv + vec2(0.0, pixel.y), 0.0));
    float eyeHeight = surfaceDistance * max(-rayDirection.y, 0.02);
    vec2 footprintX = (rayX.xz / max(-rayX.y, 0.02) - rayDirection.xz / max(-rayDirection.y, 0.02)) * eyeHeight;
    vec2 footprintY = (rayY.xz / max(-rayY.y, 0.02) - rayDirection.xz / max(-rayDirection.y, 0.02)) * eyeHeight;
    float footprint = sqrt(max(length(footprintX), 1e-6) * max(length(footprintY), 1e-6));

    float steepness = WaveSteepness(position.xz, depth);
    Surface surface = SampleWaves(position.xz, footprintX, footprintY, steepness);
    vec3 wallNormal = entries.x > entries.y ? vec3(-sign(rayDirection.x), 0.0, 0.0) : vec3(0.0, 0.0, -sign(rayDirection.z));
    vec3 normal     = side ? wallNormal : normalize(vec3(-surface.slope.x, 1.0, -surface.slope.y));
    vec3 view       = -rayDirection;
    float nDotV     = dot(normal, view);
    if (nDotV < 0.03)
        normal = normalize(normal + view * (0.03 - nDotV));
    nDotV = max(dot(normal, view), 0.03);

    vec3 toSun          = normalize(-u_SunDirection);
    vec2 terrainUv      = WorldToTerrainUv(position.xz);
    float sunVisibility = textureLod(u_SeaShadow, terrainUv, 0.0).r * TF3D_CloudShadow(position);
    vec3 sunLight       = u_SunColor * u_SunIntensity * sunVisibility;
    vec3 skyLight       = SkyIrradiance(vec3(0.0, 1.0, 0.0));
    vec3 surfaceLight   = sunLight * max(toSun.y, 0.0) + skyLight;

    vec3 extinction  = WaterExtinction();
    float sceneDepth = textureLod(u_SceneDepth, screenUv, 0.0).r;
    vec3 bed         = tf3d_unproject(u_InverseProjectionView, screenUv, sceneDepth);
    vec2 bedUv       = screenUv;
    if (!side && u_RefractionStrength > 0.0) {
        float swayFilter = max(WaveTileSize() * 0.05, footprint * 3.0);
        Surface swell    = SampleWaves(position.xz, vec2(swayFilter, 0.0), vec2(0.0, swayFilter), steepness);
        float swayDepth  = min(max(u_SeaWorldHeight - bed.y, 0.0), WaveTileSize() * 0.4);
        vec4 target      = u_ProjectionView * vec4(bed - vec3(swell.slope.x, 0.0, swell.slope.y) * swayDepth * 0.25 * u_RefractionStrength, 1.0);
        vec2 targetUv    = clamp(target.xy / target.w * 0.5 + 0.5, pixel, 1.0 - pixel);
        vec3 candidate   = tf3d_unproject(u_InverseProjectionView, targetUv, textureLod(u_SceneDepth, targetUv, 0.0).r);
        if (candidate.y < u_SeaWorldHeight && all(greaterThan(candidate.xz, minimumXZ)) && all(lessThan(candidate.xz, maximumXZ))) {
            bed   = candidate;
            bedUv = targetUv;
        }
    }
    bool bedVisible = all(greaterThan(bed.xz, minimumXZ - 0.001)) && all(lessThan(bed.xz, maximumXZ + 0.001)) && sceneDepth < 1.0;
    float bedDepth  = bedVisible ? max(u_SeaWorldHeight - bed.y, 0.0) : 0.0;
    float viewPath  = bedVisible ? distance(position, bed) : boxExit - surfaceDistance;
    vec3 sunInWater = refract(-toSun, vec3(0.0, 1.0, 0.0), AIR_TO_WATER);
    float sunPath   = bedDepth / max(-sunInWater.y, 0.5);

    vec3 bedColor    = textureLod(u_SceneColor, bedUv, 0.0).rgb;
    float blurRadius = min(0.05 * min(viewPath, bedDepth * 2.0) / max(footprint, 1e-6), 14.0);
    if (bedVisible && blurRadius > 0.75) {
        const int TAPS  = 10;
        float weightSum = 1.0;
        for (int index = 0; index < TAPS; ++index) {
            float angle = float(index) * TF3D_GOLDEN_ANGLE;
            vec2 tapUv  = clamp(bedUv + vec2(cos(angle), sin(angle)) * sqrt((float(index) + 0.5) / float(TAPS)) * blurRadius * pixel, pixel, 1.0 - pixel);
            vec3 tap    = tf3d_unproject(u_InverseProjectionView, tapUv, textureLod(u_SceneDepth, tapUv, 0.0).r);
            if (tap.y > u_SeaWorldHeight || any(lessThan(tap.xz, minimumXZ)) || any(greaterThan(tap.xz, maximumXZ)))
                continue;
            bedColor += textureLod(u_SceneColor, tapUv, 0.0).rgb;
            weightSum += 1.0;
        }
        bedColor /= weightSum;
    }
    if (bedVisible && u_CausticStrength > 0.0 && toSun.y > 0.0) {
        vec2 bedTerrainUv = WorldToTerrainUv(bed.xz);
        float bedSun      = u_HasTerrainSelfShadow ? textureLod(u_TerrainSelfShadow, bedTerrainUv, 0.0).r : 1.0;
        float fade        = smoothstep(0.0, WaveTileSize() * 0.02, bedDepth) * exp(-2.0 * bedDepth / max(u_DepthScale, 0.001)) *
                     (1.0 - smoothstep(0.002, 0.012, footprint / WaveTileSize()));
        if (fade > 0.01)
            bedColor *= mix(1.0, Caustics(bed, bedDepth, WaveSteepness(bed.xz, bedDepth), footprint), 0.7 * bedSun * fade * min(u_CausticStrength, 1.4));
    }

    vec3 pathTransmittance = exp(-extinction * viewPath);
    vec3 bedTransmittance  = exp(-extinction * (viewPath + sunPath));
    float shallowness      = exp(-1.5 * depth / max(u_DepthScale, 0.001));
    vec3 scatterColor      = u_DeepColor + u_ShallowColor * 0.22 * shallowness * u_ScatterStrength;
    float below            = max(u_SeaWorldHeight - position.y, 0.0);
    vec3 water             = bedColor * bedTransmittance +
                 scatterColor * TF3D_INV_PI * surfaceLight * exp(-extinction * below) * (1.0 - pathTransmittance);

    vec3 color;
    float foam = 0.0;
    if (side) {
        color     = water + skyLight * TF3D_INV_PI * 0.02 * u_ReflectionStrength;
        float rim = 1.0 - smoothstep(0.0, max(u_TerrainWorldSize.x * 0.0012, footprint), below);
        color += u_ShallowColor * TF3D_INV_PI * surfaceLight * rim * 0.5;
    } else {
        // Light leaking through crests that stand between the viewer and the sun.
        float crest     = clamp(surface.height / max(WaveTileSize() * steepness * 0.05, 1e-5), 0.0, 1.0);
        float backlight = pow(max(dot(rayDirection, toSun), 0.0), 3.0);
        water += u_ShallowColor * TF3D_INV_PI * sunLight * crest * backlight * u_ScatterStrength * 0.6;

        float slopeDeviation = sqrt(surface.variance);
        float fresnel        = 0.02 + 0.98 * pow(1.0 - nDotV, 5.0 * exp(-2.69 * slopeDeviation)) / (1.0 + 22.7 * pow(slopeDeviation, 1.5));
        float alphaSquared   = clamp(surface.variance + 0.0004 + u_SunAngularRadius * u_SunAngularRadius * 0.25, 0.0004, 1.0);
        vec3 reflection      = ReflectScene(position, reflect(rayDirection, normal), clamp(sqrt(sqrt(alphaSquared)) * 0.6, 0.0, 1.0), fresnel);
        color                = mix(water, reflection, clamp(fresnel * u_ReflectionStrength, 0.0, 1.0));

        vec3 halfVector    = normalize(toSun + view);
        float nDotH        = max(dot(normal, halfVector), 0.0);
        float nDotL        = max(dot(normal, toSun), 0.0);
        float denominator  = nDotH * nDotH * (alphaSquared - 1.0) + 1.0;
        float distribution = alphaSquared / (TF3D_PI * denominator * denominator);
        float sunFresnel   = 0.02 + 0.98 * pow(1.0 - max(dot(view, halfVector), 0.0), 5.0);
        float visibility   = 0.5 / max(mix(2.0 * nDotL * nDotV, nDotL + nDotV, sqrt(alphaSquared)), 0.02);
        color += sunLight * min(distribution * visibility * sunFresnel * nDotL, 40.0) * u_SpecularIntensity;

        float shoreDistance = textureLod(u_ShoreDistance, terrainUv, 0.0).r;
        float shoreWidth    = max(u_ShorefoamWidth, 0.001) * u_TerrainWorldSize.x * 0.06;
        float along         = ValueNoise(position.xz / shoreWidth * 0.35);
        float swash         = 0.5 + 0.5 * sin(u_Time * 0.6 + along * 12.0);
        float contact       = 1.0 - smoothstep(0.0, shoreWidth * mix(0.25, 0.55, swash), shoreDistance);
        float front         = shoreWidth * mix(0.45, 0.95, fract(u_Time * 0.06 + along * 2.0));
        float wash          = (1.0 - smoothstep(0.0, shoreWidth * 0.18, abs(shoreDistance - front))) * (1.0 - smoothstep(0.6, 0.95, front / shoreWidth));
        float whitecaps     = smoothstep(0.55, 1.1, crest * u_WaveHeight) * 0.8;
        float coverage      = clamp(max(max(contact * 0.8, wash * 0.5), whitecaps) * u_FoamIntensity * 1.5, 0.0, 0.95);
        if (coverage > 0.01) {
            float foamScale = 90.0 / u_TerrainWorldSize.x;
            foam            = FoamPattern(position.xz * foamScale, coverage, footprint * foamScale);
        }
        color = mix(color, u_FoamColor * TF3D_INV_PI * (surfaceLight + sunLight * nDotL * 0.2), foam * 0.85);
    }

    color       = TF3D_ApplyAtmosphere(max(color, vec3(0.0)), u_CameraPosition, position);
    float alpha = side ? 1.0 : max(smoothstep(0.0, max(u_TerrainWorldSize.x * 0.0008, footprint * 0.5), depth), foam);
    FragColor   = vec4(color, alpha);
}
