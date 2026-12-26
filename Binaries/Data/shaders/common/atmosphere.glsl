#ifndef TF3D_ATMOSPHERE_GLSL
#define TF3D_ATMOSPHERE_GLSL

uniform samplerCube u_AtmosphereSky;
uniform float u_AtmosphereSkyLod;
uniform float u_AtmosphereSkyScale;
uniform float u_AtmosphereWorldSize;
uniform float u_HazeDensity;
uniform float u_HazeStartDistance;
uniform float u_MistDensity;
uniform float u_MistHeight;
uniform float u_MistBaseHeight;
uniform bool u_StudioBackdrop;
uniform vec3 u_StudioColor;
uniform sampler2D u_CloudShadowMap;
uniform float u_CloudShadowStrength;
uniform float u_CloudShadowHalfSize;
uniform float u_CloudShadowPlaneHeight;
uniform float u_CloudShadowTop;
uniform vec3 u_CloudShadowSunDirection;

const vec3 TF3D_HAZE_EXTINCTION = vec3(0.72, 0.95, 1.35);

vec3 TF3D_AtmosphereSkyColor(vec3 viewDirection)
{
    vec3 direction = normalize(vec3(viewDirection.x, max(viewDirection.y, 0.015), viewDirection.z));
    return textureLod(u_AtmosphereSky, direction, u_AtmosphereSkyLod).rgb * u_AtmosphereSkyScale;
}

vec3 TF3D_ApplyAtmosphere(vec3 color, vec3 cameraPosition, vec3 worldPosition)
{
    if (u_HazeDensity <= 0.0 && u_MistDensity <= 0.0)
        return color;

    vec3 offset        = worldPosition - cameraPosition;
    float viewDistance = max(length(offset), 1e-5);
    float hazeDistance = max(viewDistance - u_HazeStartDistance, 0.0) / u_AtmosphereWorldSize;
    vec3 hazeDepth     = TF3D_HAZE_EXTINCTION * u_HazeDensity * hazeDistance * (1.0 + 0.5 * hazeDistance);
    float mistDepth    = 0.0;

    if (u_MistDensity > 0.0) {
        float cameraDensity  = exp(-max(cameraPosition.y - u_MistBaseHeight, 0.0) / u_MistHeight);
        float surfaceDensity = exp(-max(worldPosition.y - u_MistBaseHeight, 0.0) / u_MistHeight);
        float heightChange   = (worldPosition.y - cameraPosition.y) / u_MistHeight;
        float meanDensity    = abs(heightChange) > 0.01
                                   ? abs(cameraDensity - surfaceDensity) / abs(heightChange)
                                   : 0.5 * (cameraDensity + surfaceDensity);
        mistDepth            = u_MistDensity * meanDensity * viewDistance / u_AtmosphereWorldSize;
    }

    vec3 skyColor      = TF3D_AtmosphereSkyColor(offset / viewDistance);
    vec3 hazeColor     = u_StudioBackdrop ? u_StudioColor : skyColor;
    vec3 opticalDepth  = hazeDepth + vec3(mistDepth);
    vec3 airColor      = (hazeColor * hazeDepth + skyColor * mistDepth) / max(opticalDepth, vec3(1e-6));
    vec3 transmittance = exp(-opticalDepth);
    return color * transmittance + airColor * (1.0 - transmittance);
}

float TF3D_CloudShadow(vec3 worldPosition)
{
    if (u_CloudShadowStrength <= 0.0)
        return 1.0;

    vec3 toSun = normalize(-u_CloudShadowSunDirection);
    vec2 plane = worldPosition.xz + toSun.xz * ((u_CloudShadowPlaneHeight - worldPosition.y) / toSun.y);
    vec2 mapUv = plane / (2.0 * u_CloudShadowHalfSize) + 0.5;
    if (any(lessThan(mapUv, vec2(0.0))) || any(greaterThan(mapUv, vec2(1.0))))
        return 1.0;

    float height = (worldPosition.y - u_CloudShadowPlaneHeight) / (u_CloudShadowTop - u_CloudShadowPlaneHeight);
    if (height >= 1.0)
        return 1.0;
    vec4 levels    = textureLod(u_CloudShadowMap, mapUv, 0.0);
    float level    = max(height, 0.0) * 4.0;
    int lower      = min(int(level), 3);
    float sunlight = mix(levels[lower], lower < 3 ? levels[lower + 1] : 1.0, level - float(lower));
    return mix(1.0, sunlight, u_CloudShadowStrength);
}

#endif
