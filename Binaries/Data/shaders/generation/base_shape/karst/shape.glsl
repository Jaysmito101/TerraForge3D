#include "common/noise_2d.glsl"
#include "common/base_shape_helpers.glsl"
#include "common/base_shape_terrain_helpers.glsl"

float standingGround(vec2 p, float cavitySize, float softness)
{
    ivec2 cell      = ivec2(floor(p));
    float flatFloor = mix(0.72f, 0.0f, softness);
    float ground    = 1.0f;
    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            ivec2 neighbour = cell + ivec2(x, y);
            vec3 random     = tf3d_hash_cell(ivec3(neighbour, 0), u_Seed ^ (u_NoiseSeed * 7919));
            vec2 centre     = vec2(neighbour) + vec2(0.5f) + (random.xy - vec2(0.5f)) * 0.8f;
            float radius    = cavitySize * mix(0.45f, 1.15f, random.z * random.z);
            float depth     = mix(0.7f, 1.0f, fract(random.z * 7.3f));
            ground *= 1.0f - depth * (1.0f - tf3d_shape_smootherstep(flatFloor, 1.0f, length(p - centre) / radius));
        }
    }
    return ground;
}

float evaluateBaseShape(vec2 uv, vec3 seed)
{
    float scale   = tf3d_shape_positive(u_Scale, 0.1f);
    float detail  = tf3d_shape_positive(u_NoiseFrequency, 0.0001f) / 0.15f;
    vec2 p        = tf3d_shape_domain(uv, scale, u_Rotation, u_Offset);
    float density = 2.0f * scale;
    p             = tf3d_shape_user_warp(p, tf3d_shape_seed(u_Seed, 0));

    vec2 bent        = p + 0.13f * tf3d_shape_noise_vec2(p * 1.3f * detail, tf3d_shape_seed(u_Seed, 1)) + 0.045f * tf3d_shape_noise_vec2(p * 4.3f * detail, tf3d_shape_seed(u_Seed, 2)) + 0.014f * tf3d_shape_noise_vec2(p * 11.0f * detail, tf3d_shape_seed(u_Seed, 3)) * tf3d_shape_octave_weight(density * 11.0f * detail);
    float cavitySize = clamp(u_CavitySize, 0.08f, 0.85f) * 1.25f;
    float softness   = clamp((u_Softness - 0.5f) / 1.5f, 0.0f, 1.0f);
    float ground     = standingGround(bent, cavitySize, softness);

    float plateau     = 0.62f + 0.26f * tf3d_shape_eroded_fbm(p * 0.5f * detail, density * 0.5f * detail, 9, 2.0f, 0.45f, 1.2f, tf3d_shape_seed(u_Seed, 4));
    float floorHeight = 0.10f + 0.07f * tf3d_shape_fbm(p * 1.1f * detail, density * 1.1f * detail, 7, 2.0f, 0.45f, tf3d_shape_seed(u_Seed, 5));
    float height      = mix(plateau, floorHeight, (1.0f - ground) * clamp(u_CavityDepth, 0.0f, 1.0f));
    return clamp(height, 0.0f, 1.0f) * clamp(u_Strength, 0.0f, 4.0f);
}
