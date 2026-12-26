#include "common/noise_2d.glsl"
#include "common/base_shape_helpers.glsl"
#include "common/base_shape_terrain_helpers.glsl"

float evaluateBaseShape(vec2 uv, vec3 seed)
{
    float scale     = tf3d_shape_positive(u_Scale, 0.001f);
    float frequency = 0.32f * tf3d_shape_positive(u_NoiseFrequency, 0.0001f);
    vec2 p          = tf3d_shape_domain(uv, scale, u_Rotation, u_Offset) * frequency;
    float density   = 2.0f * scale * frequency;
    p               = tf3d_shape_user_warp(p, tf3d_shape_seed(u_Seed, 0));

    vec2 bent = p + 0.16f * tf3d_shape_noise_vec2(p * 1.3f, tf3d_shape_seed(u_Seed, 1)) + 0.03f * tf3d_shape_noise_vec2(p * 4.1f, tf3d_shape_seed(u_Seed, 2));

    int levels   = clamp(u_Levels, 1, 24);
    float gain   = mix(0.32f, 0.74f, clamp(u_DampingFactor, 0.0f, 0.99f));
    float ridges = tf3d_shape_ridged(bent, density, levels, 2.0f, gain, tf3d_shape_seed(u_Seed, 3));

    float massif = smoothstep(-0.65f, 0.75f, tf3d_shape_fbm(p * 0.55f, density * 0.55f, 3, 2.0f, 0.45f, tf3d_shape_seed(u_Seed, 4)));
    float height = ridges * mix(0.45f, 1.25f, massif) + 0.22f * massif;
    return clamp(height, 0.0f, 1.5f) * clamp(u_Strength, 0.0f, 4.0f);
}
