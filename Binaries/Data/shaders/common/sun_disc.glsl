#ifndef TF3D_SUN_DISC_GLSL
#define TF3D_SUN_DISC_GLSL

#include "common/hash.glsl"
#include "common/sampling.glsl"

vec3 TF3D_SunDiscDirection(vec3 toSun, float angularRadius, float radius, float angle)
{
    return normalize(tf3d_tangentFrame(toSun) * vec3(vec2(cos(angle), sin(angle)) * radius * tan(angularRadius), 1.0));
}

vec3 TF3D_SampleSunDisc(vec3 toSun, float angularRadius, int sampleIndex, ivec2 pixel)
{
    if (sampleIndex == 0 || angularRadius <= 0.0)
        return toSun;

    float noise = tf3d_interleaved_gradient_noise(pixel);
    vec2 point  = tf3d_sampleR2(sampleIndex, vec2(noise, fract(noise * 57.0)));
    return TF3D_SunDiscDirection(toSun, angularRadius, sqrt(point.x), TF3D_TWO_PI * point.y);
}

#endif
