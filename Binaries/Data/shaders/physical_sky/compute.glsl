#version 430 core

layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

layout(binding = 0, rgba16f) writeonly uniform imageCube u_Output;

uniform vec3 u_ToSun;
uniform vec3 u_SunIrradiance;
uniform float u_Turbidity;
uniform vec3 u_GroundAlbedo;

#include "common/math.glsl"
#include "common/cubemap.glsl"

const float PLANET_RADIUS     = 6360.0e3;
const float ATMOSPHERE_RADIUS = 6460.0e3;
const float OBSERVER_HEIGHT   = 500.0;
const int VIEW_STEPS          = 32;
const int SUN_STEPS           = 8;

const vec3 RAYLEIGH_SCATTERING = vec3(5.802e-6, 13.558e-6, 33.1e-6);
const float MIE_SCATTERING     = 3.996e-6;
const float MIE_EXTINCTION     = 4.440e-6;
const vec3 OZONE_ABSORPTION    = vec3(0.650e-6, 1.881e-6, 0.085e-6);

vec2 IntersectSphere(vec3 origin, vec3 direction, float radius)
{
    float b            = dot(origin, direction);
    float c            = dot(origin, origin) - radius * radius;
    float discriminant = b * b - c;
    if (discriminant < 0.0)
        return vec2(-1.0);
    float root = sqrt(discriminant);
    return vec2(-b - root, -b + root);
}

vec3 MediumDensity(float height)
{
    return vec3(exp(-height / 8000.0), exp(-height / 1200.0) * u_Turbidity,
                max(0.0, 1.0 - abs(height - 25.0e3) / 15.0e3));
}

vec3 Extinction(vec3 depth)
{
    return RAYLEIGH_SCATTERING * depth.x + vec3(MIE_EXTINCTION * depth.y) + OZONE_ABSORPTION * depth.z;
}

vec3 SunTransmittance(vec3 position)
{
    if (IntersectSphere(position, u_ToSun, PLANET_RADIUS).x > 0.0)
        return vec3(0.0);
    float stepLength = IntersectSphere(position, u_ToSun, ATMOSPHERE_RADIUS).y / float(SUN_STEPS);
    vec3 depth       = vec3(0.0);
    for (int index = 0; index < SUN_STEPS; ++index) {
        vec3 samplePosition = position + u_ToSun * stepLength * (float(index) + 0.5);
        depth += MediumDensity(length(samplePosition) - PLANET_RADIUS) * stepLength;
    }
    return exp(-Extinction(depth));
}

void main()
{
    ivec2 size       = imageSize(u_Output);
    ivec3 coordinate = ivec3(gl_GlobalInvocationID);
    if (any(greaterThanEqual(coordinate.xy, size)))
        return;

    vec3 direction       = tf3d_cube_direction(coordinate, vec2(size));
    vec3 origin          = vec3(0.0, PLANET_RADIUS + OBSERVER_HEIGHT, 0.0);
    float groundDistance = IntersectSphere(origin, direction, PLANET_RADIUS).x;
    bool hitsGround      = groundDistance > 0.0;
    float rayLength      = hitsGround ? groundDistance : IntersectSphere(origin, direction, ATMOSPHERE_RADIUS).y;

    float cosine        = dot(direction, u_ToSun);
    float rayleighPhase = 3.0 / (16.0 * TF3D_PI) * (1.0 + cosine * cosine);
    const float g       = 0.76;
    float miePhase      = 3.0 / (8.0 * TF3D_PI) * (1.0 - g * g) * (1.0 + cosine * cosine) /
                     ((2.0 + g * g) * pow(1.0 + g * g - 2.0 * g * cosine, 1.5));

    vec3 radiance      = vec3(0.0);
    vec3 transmittance = vec3(1.0);
    float previous     = 0.0;
    for (int index = 0; index < VIEW_STEPS; ++index) {
        float fraction   = float(index + 1) / float(VIEW_STEPS);
        float next       = rayLength * fraction * fraction;
        float stepLength = next - previous;
        vec3 position    = origin + direction * (previous + 0.5 * stepLength);
        previous         = next;

        vec3 density  = MediumDensity(length(position) - PLANET_RADIUS);
        vec3 sun      = SunTransmittance(position);
        vec3 rayleigh = RAYLEIGH_SCATTERING * density.x;
        vec3 mie      = vec3(MIE_SCATTERING * density.y);

        vec3 source = sun * (rayleigh * rayleighPhase + mie * miePhase) +
                      pow(sun, vec3(0.4)) * (rayleigh + mie) * vec3(0.66, 0.70, 0.86) / (4.0 * TF3D_PI);
        vec3 stepExtinction    = Extinction(density);
        vec3 stepTransmittance = exp(-stepExtinction * stepLength);
        radiance += transmittance * source * (1.0 - stepTransmittance) / max(stepExtinction, vec3(1e-9));
        transmittance *= stepTransmittance;
    }

    if (hitsGround) {
        vec3 position = origin + direction * groundDistance * 0.9999;
        float nDotL   = max(dot(normalize(position), u_ToSun), 0.0);
        radiance += transmittance * u_GroundAlbedo / TF3D_PI * SunTransmittance(position) * (nDotL + 0.12);
    }

    radiance = radiance * u_SunIrradiance + vec3(0.0004, 0.0006, 0.0011);
    imageStore(u_Output, coordinate, vec4(radiance, 1.0));
}
