#include "common/noise_2d.glsl"
#include "common/base_shape_helpers.glsl"
#include "common/base_shape_terrain_helpers.glsl"

float swell(float phase)
{
    return pow(0.5f + 0.5f * cos(phase), 1.35f);
}

float evaluateBaseShape(vec2 uv, vec3 seed)
{
    float scale   = tf3d_shape_positive(u_Scale, 0.001f);
    float detail  = tf3d_shape_positive(u_NoiseFrequency, 0.0001f) / 0.15f;
    vec2 p        = tf3d_shape_domain(uv, scale, u_Rotation, u_Offset);
    float density = 2.0f * scale;
    p             = tf3d_shape_user_warp(p, tf3d_shape_seed(u_Seed, 0));

    float period     = max(clamp(u_Wavelength, 0.2f, 16.0f) * 0.12f, 6.0f * density / float(u_Resolution));
    float distortion = clamp(u_Distortion, 0.0f, 1.0f);

    float bend       = 1.6f * tf3d_shape_noise(p * 0.55f * detail, tf3d_shape_seed(u_Seed, 1)) + 0.35f * tf3d_shape_noise(p * vec2(1.1f, 1.7f) * detail, tf3d_shape_seed(u_Seed, 2));
    float phase      = TF3D_TWO_PI * (p.x / period + bend * distortion);
    vec2 crossing    = tf3d_shape_rotate(p, 24.0f);
    float crossPhase = TF3D_TWO_PI * (crossing.x / (period * 1.27f) + bend * distortion * 0.7f + 0.31f);

    float group = 0.72f + 0.42f * distortion * tf3d_shape_noise(p * vec2(0.5f, 0.8f) * detail, tf3d_shape_seed(u_Seed, 3));
    float wave  = swell(phase) * group + 0.38f * distortion * swell(crossPhase);

    float base   = 0.5f + 0.5f * tf3d_shape_eroded_fbm(p * 0.7f * detail, density * 0.7f * detail, u_Octaves, 2.0f, 0.45f, 1.0f, tf3d_shape_seed(u_Seed, 4));
    float amount = clamp(u_WaveAmount, 0.0f, 1.0f);
    float height = mix(base, wave, amount);
    return clamp(height, 0.0f, 1.3f) * clamp(u_Strength, 0.0f, 4.0f);
}
