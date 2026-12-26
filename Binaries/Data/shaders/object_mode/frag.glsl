#version 430 core

out vec4 FragColor;

in VertexData
{
    vec3 position;
    vec3 basePosition;
    vec3 normal;
    vec4 texCoord;
}
fragmentInput;

layout(TF3D_FIELD_FORMAT, binding = 0) readonly uniform image2D u_Heightmap;

uniform sampler2D u_SlopeTexture;
uniform bool u_HasSlopeTexture;
uniform sampler2D u_TerrainSelfShadow;
uniform bool u_HasTerrainSelfShadow;
uniform sampler2D u_TerrainAmbient;
uniform bool u_HasTerrainAmbient;
uniform sampler2D u_TerrainGI;
uniform bool u_HasTerrainGI;
uniform sampler2D u_TerrainCavity;
uniform bool u_HasTerrainCavity;
uniform float u_CreaseDarkening;
uniform float u_RidgeBrightening;

const float EPSILON                = 0.0001;
const float UV_DETERMINANT_EPSILON = 1e-12;

uniform vec3 u_MaterialAlbedo;
uniform vec3 u_SideAlbedo;
uniform float u_MaterialRoughness;
uniform float u_MaterialSpecular;
uniform bool u_HasSea;
uniform float u_SeaWorldHeight;

uniform int u_Resolution;
uniform float u_TileSize;
uniform bool u_InvertNormals;
uniform vec3 u_CameraPosition;
uniform bool u_ViewNormals;
uniform bool u_ViewSlope;
uniform bool u_ViewTerrainSelfShadow;
uniform bool u_ViewTerrainAmbient;
uniform bool u_ViewTerrainBentNormal;
uniform bool u_ViewTerrainCavity;
uniform float u_Exposure;

uniform vec3 u_SunDirection;
uniform vec3 u_SunColor;
uniform float u_SunIntensity;

uniform bool u_EnableSkyLight;
uniform float u_SkyLightIntensity;
uniform samplerCube u_IrradianceMap;
uniform samplerCube u_SpecularMap;
uniform sampler2D u_BrdfLut;

uniform bool u_RequiresDrawBrush;
uniform vec4 u_BrushSettings0;
uniform vec3 u_MaskColor;
uniform bool u_DrawMask;
uniform bool u_InvertMask;
uniform bool u_SignedMask;
uniform sampler2D u_MaskTexture;

#include "common/brdf.glsl"
#include "common/color.glsl"
#include "common/height_sampling.glsl"
#include "common/heightfield_pyramid_sampling.glsl"
#include "common/atmosphere.glsl"

vec2 SampleTerrainGradient(vec2 texCoord)
{
    if (!u_HasSlopeTexture)
        return SampleHeightGradient(texCoord);

    vec2 texCoordDx      = dFdx(texCoord);
    vec2 texCoordDy      = dFdy(texCoord);
    vec2 sampledGradient = textureGrad(u_SlopeTexture, texCoord, texCoordDx, texCoordDy).rg;
    bool finiteGradient  = all(equal(sampledGradient, sampledGradient)) &&
                          all(lessThan(abs(sampledGradient), vec2(1000000.0)));
    bool hasGradientSignal = dot(abs(sampledGradient), vec2(1.0)) > 0.0000001;
    return finiteGradient && hasGradientSignal ? sampledGradient : SampleHeightGradient(texCoord);
}

vec3 calculateNormal()
{
    if (fragmentInput.texCoord.z > 0.5f) {
        vec3 solidNormal = normalize(fragmentInput.normal);
        return u_InvertNormals ? -solidNormal : solidNormal;
    }
    vec3 baseNormal     = normalize(fragmentInput.normal);
    vec2 texCoord       = fragmentInput.texCoord.xy;
    vec2 texCoordDx     = dFdx(texCoord);
    vec2 texCoordDy     = dFdy(texCoord);
    vec3 basePositionDx = dFdx(fragmentInput.basePosition);
    vec3 basePositionDy = dFdy(fragmentInput.basePosition);

    float uvDeterminant = texCoordDx.x * texCoordDy.y - texCoordDx.y * texCoordDy.x;
    if (abs(uvDeterminant) < UV_DETERMINANT_EPSILON) {
        vec3 fallbackCross  = cross(basePositionDx, basePositionDy);
        vec3 fallbackNormal = length(fallbackCross) > EPSILON ? normalize(fallbackCross) : baseNormal;
        if (dot(fallbackNormal, baseNormal) < 0.0)
            fallbackNormal = -fallbackNormal;
        return u_InvertNormals ? -fallbackNormal : fallbackNormal;
    }
    vec3 baseTangentU = (basePositionDx * texCoordDy.y - basePositionDy * texCoordDx.y) / uvDeterminant;
    vec3 baseTangentV = (basePositionDy * texCoordDx.x - basePositionDx * texCoordDy.x) / uvDeterminant;

    vec2 heightGradient  = SampleTerrainGradient(texCoord);
    vec3 terrainTangentU = baseTangentU + baseNormal * heightGradient.x;
    vec3 terrainTangentV = baseTangentV + baseNormal * heightGradient.y;
    vec3 normal          = normalize(cross(terrainTangentU, terrainTangentV));
    if (dot(normal, baseNormal) < 0.0)
        normal = -normal;
    return u_InvertNormals ? -normal : normal;
}

float CalculateSpecularRoughness(vec3 normal)
{
    float normalVariance                = 0.5 * (dot(dFdx(normal), dFdx(normal)) +
                                  dot(dFdy(normal), dFdy(normal)));
    const float specularAAStrength      = 0.35;
    const float maxVarianceContribution = 0.20;
    float varianceContribution          = min(max(normalVariance, 0.0) * specularAAStrength, maxVarianceContribution);
    return sqrt(clamp(u_MaterialRoughness * u_MaterialRoughness + varianceContribution, 0.0, 1.0));
}

vec3 FresnelSchlick(float cosTheta, vec3 F0)
{
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 FresnelSchlickRoughness(float cosTheta, vec3 F0, float roughness)
{
    return F0 + (max(vec3(1.0 - roughness), F0) - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

float SampleTerrainSelfShadow()
{
    if (!u_HasTerrainSelfShadow || fragmentInput.texCoord.z > 0.5f)
        return 1.0;
    return texture(u_TerrainSelfShadow, clamp(fragmentInput.texCoord.xy, vec2(0.0), vec2(1.0))).r;
}

float SampleTerrainAmbientVisibility()
{
    if (!u_HasTerrainAmbient || fragmentInput.texCoord.z > 0.5f)
        return 1.0;
    return texture(u_TerrainAmbient, clamp(fragmentInput.texCoord.xy, vec2(0.0), vec2(1.0))).r;
}

vec3 SampleTerrainBentNormal(vec3 fallbackNormal)
{
    if (!u_HasTerrainAmbient || fragmentInput.texCoord.z > 0.5f)
        return fallbackNormal;
    return TF3D_OctahedralDecode(texture(u_TerrainAmbient, clamp(fragmentInput.texCoord.xy, vec2(0.0), vec2(1.0))).gb);
}

vec3 SampleTerrainGI()
{
    if (!u_HasTerrainGI || fragmentInput.texCoord.z > 0.5f)
        return vec3(0.0);
    return max(texture(u_TerrainGI, clamp(fragmentInput.texCoord.xy, vec2(0.0), vec2(1.0))).rgb, vec3(0.0));
}

float SampleTerrainCavity()
{
    if (!u_HasTerrainCavity || fragmentInput.texCoord.z > 0.5f)
        return 0.0;
    return texture(u_TerrainCavity, clamp(fragmentInput.texCoord.xy, vec2(0.0), vec2(1.0))).r;
}

vec3 EvaluateSun(vec3 N, vec3 V, vec3 albedo, vec3 F0, float roughness)
{
    vec3 L      = normalize(-u_SunDirection);
    vec3 H      = normalize(V + L);
    float nDotV = max(dot(N, V), 0.0);
    float nDotL = max(dot(N, L), 0.0);
    float nDotH = max(dot(N, H), 0.0);
    float vDotH = max(dot(V, H), 0.0);
    if (nDotL <= 0.0 || nDotV <= 0.0)
        return vec3(0.0);

    vec3 F        = FresnelSchlick(vDotH, F0);
    float D       = tf3d_ggx_distribution(nDotH, roughness);
    float G       = tf3d_smith_geometry(nDotV, nDotL, roughness);
    vec3 specular = (D * G * F) / max(4.0 * nDotV * nDotL, EPSILON);
    vec3 diffuse  = (1.0 - F) * albedo * TF3D_INV_PI;
    vec3 radiance = u_SunColor * u_SunIntensity * TF3D_CloudShadow(fragmentInput.position);
    return (diffuse + specular) * radiance * nDotL * SampleTerrainSelfShadow();
}

float SpecularOcclusion(vec3 reflectionDirection, vec3 bentNormal, float ambientVisibility, float roughness)
{
    float visibleAngle = acos(sqrt(clamp(1.0 - ambientVisibility, 0.0, 1.0)));
    float lobeAngle    = mix(0.08, 0.95, roughness);
    float separation   = acos(clamp(dot(bentNormal, reflectionDirection), -1.0, 1.0));
    return 1.0 - smoothstep(visibleAngle - lobeAngle, visibleAngle + lobeAngle, separation);
}

vec3 EvaluateImageBasedLighting(vec3 N, vec3 bentNormal, vec3 V, vec3 albedo, vec3 F0, float roughness, float ambientVisibility, vec3 bouncedIrradiance)
{
    if (!u_EnableSkyLight)
        return vec3(0.0);

    float nDotV = max(dot(N, V), 0.0);
    vec3 F      = FresnelSchlickRoughness(nDotV, F0, roughness);
    vec3 kD     = 1.0 - F;

    // The irradiance precompute stores the integrated incoming diffuse light.
    vec3 irradiance = textureLod(u_IrradianceMap, bentNormal, 0.0).rgb * ambientVisibility;
    vec3 diffuse    = irradiance * albedo * kD * TF3D_INV_PI;

    // The prefiltered cubemap contains the environment convolution for each
    // roughness mip. The BRDF LUT supplies the view/Fresnel integration term.
    vec3 reflectionDirection    = reflect(-V, N);
    float maxSpecularLod        = max(float(textureQueryLevels(u_SpecularMap) - 1), 0.0);
    vec3 prefilteredEnvironment = textureLod(u_SpecularMap, reflectionDirection, roughness * maxSpecularLod).rgb;
    vec2 brdf                   = texture(u_BrdfLut, vec2(nDotV, roughness)).rg;
    vec3 specularScale          = F * brdf.x + brdf.y;
    // Reflections that miss the sky see the surrounding terrain instead.
    float occlusion        = SpecularOcclusion(reflectionDirection, bentNormal, ambientVisibility, roughness);
    vec3 skyReflection     = prefilteredEnvironment * specularScale * occlusion;
    vec3 terrainReflection = bouncedIrradiance * TF3D_INV_PI * specularScale * (1.0 - occlusion);
    return (diffuse + skyReflection) * u_SkyLightIntensity + terrainReflection;
}

// Editor overlays are chosen as display colors, so undo exposure and encoding.
vec3 OverlayToScene(vec3 displayColor)
{
    return tf3d_display_to_linear(displayColor) / max(u_Exposure, 0.0001);
}

void main()
{
    vec3 normal = calculateNormal();
    if (u_ViewSlope) {
        vec2 gradient = SampleTerrainGradient(fragmentInput.texCoord.xy);
        FragColor     = vec4(clamp(gradient * 0.035 + 0.5, 0.0, 1.0), 0.0, 1.0);
        return;
    }

    if (u_ViewNormals) {
        FragColor = vec4(normal * 0.5 + 0.5, 1.0);
        return;
    }

    if (u_ViewTerrainSelfShadow) {
        float visibility = SampleTerrainSelfShadow();
        FragColor        = vec4(vec3(visibility), 1.0);
        return;
    }

    float ambientVisibility = SampleTerrainAmbientVisibility();
    vec3 bentNormal         = SampleTerrainBentNormal(normal);
    if (u_ViewTerrainAmbient) {
        FragColor = vec4(vec3(ambientVisibility), 1.0);
        return;
    }
    if (u_ViewTerrainBentNormal) {
        FragColor = vec4(bentNormal * 0.5 + 0.5, 1.0);
        return;
    }

    float cavity = SampleTerrainCavity();
    if (u_ViewTerrainCavity) {
        FragColor = vec4(vec3(cavity * 0.5 + 0.5), 1.0);
        return;
    }

    float relief            = 1.0 + max(cavity, 0.0) * u_RidgeBrightening - max(-cavity, 0.0) * u_CreaseDarkening;
    vec3 baseAlbedo         = fragmentInput.texCoord.z > 0.5 ? u_SideAlbedo : u_MaterialAlbedo;
    vec3 albedo             = clamp(baseAlbedo * relief, vec3(0.0), vec3(0.95));
    vec3 F0                 = vec3(0.08 * u_MaterialSpecular * min(relief, 1.0));
    float specularRoughness = CalculateSpecularRoughness(normal);
    if (u_HasSea && fragmentInput.texCoord.z <= 0.5) {
        // Ground at and just above the waterline is wet: darker and glossier.
        float wetness = 1.0 - smoothstep(0.0, 0.012 * u_TileSize, fragmentInput.position.y - u_SeaWorldHeight);
        albedo *= mix(vec3(1.0), vec3(0.62, 0.65, 0.68), wetness);
        specularRoughness = mix(specularRoughness, max(specularRoughness * 0.55, 0.3), wetness);
    }
    vec3 bouncedIrradiance = SampleTerrainGI();
    vec3 viewDirection     = normalize(u_CameraPosition - fragmentInput.position);
    vec3 color             = EvaluateSun(normal, viewDirection, albedo, F0, specularRoughness);
    color += EvaluateImageBasedLighting(normal, bentNormal, viewDirection, albedo, F0, specularRoughness, ambientVisibility, bouncedIrradiance);
    color += bouncedIrradiance * albedo * TF3D_INV_PI;
    color = TF3D_ApplyAtmosphere(color, u_CameraPosition, fragmentInput.position);

    if (u_DrawMask && fragmentInput.texCoord.z <= 0.5f) {
        float maskValue = texture(u_MaskTexture, fragmentInput.texCoord.xy).r;
        if (u_SignedMask) {
            if (u_InvertMask)
                maskValue = -maskValue;
            vec3 signedColor = maskValue < 0.0 ? vec3(0.08, 0.35, 1.0) : u_MaskColor;
            color            = mix(color, OverlayToScene(signedColor), clamp(abs(maskValue) * 0.65, 0.0, 1.0));
        } else {
            if (u_InvertMask)
                maskValue = 1.0 - maskValue;
            color = mix(color, OverlayToScene(u_MaskColor), clamp(maskValue * 0.65, 0.0, 1.0));
        }
    }

    if (u_RequiresDrawBrush) {
        const vec3 brushColor = vec3(1.0, 0.0, 0.0);
        float distanceVal     = length(fragmentInput.texCoord.xy - u_BrushSettings0.xy);
        float falloff         = smoothstep(u_BrushSettings0.z * (1.0 - u_BrushSettings0.w), u_BrushSettings0.z, distanceVal);
        color                 = mix(color, OverlayToScene(brushColor), (1.0 - falloff) * 0.75);
    }

    FragColor = vec4(color, 1.0);
}
