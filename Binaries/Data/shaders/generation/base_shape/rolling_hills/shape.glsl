#include "common/noise_2d.glsl"
#include "common/base_shape_helpers.glsl"
#include "common/base_shape_terrain_helpers.glsl"

float evaluateBaseShape(vec2 uv, vec3 seed)
{
    float scale     = tf3d_shape_positive(u_Scale, 0.001f);
    float frequency = 0.85f * tf3d_shape_positive(u_NoiseFrequency, 0.0001f);
    vec2 p          = tf3d_shape_domain(uv, scale, u_Rotation, u_Offset) * frequency;
    float density   = 2.0f * scale * frequency;
    p               = tf3d_shape_user_warp(p, tf3d_shape_seed(u_Seed, 0));

    float gain   = clamp(u_NoisePersistence, 0.0f, 0.95f) * 0.68f;
    float hills  = tf3d_shape_eroded_fbm(p, density, u_Octaves, u_NoiseLacunarity, gain, 1.1f, tf3d_shape_seed(u_Seed, 1));
    vec2 bent    = p + 0.2f * tf3d_shape_noise_vec2(p * 1.4f, tf3d_shape_seed(u_Seed, 2));
    float ridges = tf3d_shape_ridged(bent * 0.8f, density * 0.8f, u_Octaves, u_NoiseLacunarity, gain, tf3d_shape_seed(u_Seed, 3));
    float height = mix(0.5f + 0.62f * hills, ridges, clamp(u_RidgeAmount, 0.0f, 1.0f));
    return clamp(height, 0.0f, 1.2f) * clamp(u_Strength, 0.0f, 4.0f);
}
