#include "common/noise_2d.glsl"
#include "common/base_shape_helpers.glsl"
#include "common/base_shape_terrain_helpers.glsl"

float channelDistance(vec2 p, vec2 stretch, float seed)
{
    const float DELTA = 0.02f;
    float centre      = tf3d_shape_noise(p * stretch, seed);
    vec2 gradient     = vec2(
                        tf3d_shape_noise((p + vec2(DELTA, 0.0f)) * stretch, seed) - centre,
                        tf3d_shape_noise((p + vec2(0.0f, DELTA)) * stretch, seed) - centre) /
                    DELTA;
    return abs(centre) / sqrt(dot(gradient, gradient) + 0.02f);
}

float canyonWall(float distanceToChannel, float width, float layerShift)
{
    const float BENCHES = 3.0f;
    float x             = clamp((distanceToChannel / width - 0.22f) / 0.78f, 0.0f, 1.0f);
    float layer         = x * BENCHES + layerShift * x * (1.0f - x);
    float bench         = (floor(layer) + smoothstep(0.1f, 0.62f, fract(layer))) / BENCHES;
    return mix(tf3d_shape_smootherstep(0.0f, 1.0f, x), clamp(bench, 0.0f, 1.0f), 0.62f);
}

float evaluateBaseShape(vec2 uv, vec3 seed)
{
    float scale     = tf3d_shape_positive(u_Scale, 0.001f);
    float frequency = tf3d_shape_positive(u_NoiseFrequency, 0.0001f) / 0.54f;
    vec2 p          = tf3d_shape_domain(uv, scale, u_Rotation, u_Offset) * frequency;
    float density   = 2.0f * scale * frequency;
    p               = tf3d_shape_user_warp(p, tf3d_shape_seed(u_Seed, 0));

    float waviness = clamp(u_Waviness, 0.0f, 1.0f);
    vec2 bent      = p + waviness * (0.32f * tf3d_shape_noise_vec2(p * 1.1f, tf3d_shape_seed(u_Seed, 1)) + 0.07f * tf3d_shape_noise_vec2(p * 3.7f, tf3d_shape_seed(u_Seed, 2)));
    vec2 rough     = bent + 0.022f * tf3d_shape_noise_vec2(p * 11.0f, tf3d_shape_seed(u_Seed, 3)) * tf3d_shape_octave_weight(density * 11.0f);

    float plateau     = 0.66f + 0.24f * tf3d_shape_eroded_fbm(p * 0.8f, density * 0.8f, u_Octaves, 2.0f, 0.42f, 1.2f, tf3d_shape_seed(u_Seed, 4));
    float floorHeight = 0.08f + 0.05f * tf3d_shape_fbm(p * 1.6f, density * 1.6f, 4, 2.0f, 0.45f, tf3d_shape_seed(u_Seed, 5));

    float width        = clamp(u_Width, 0.01f, 0.9f) * 0.75f;
    float layerShift   = 0.9f * tf3d_shape_noise(p * 1.7f, tf3d_shape_seed(u_Seed, 6));
    float mainDistance = channelDistance(rough, vec2(0.38f, 0.85f), tf3d_shape_seed(u_Seed, 7));
    float mainCut      = 1.0f - canyonWall(mainDistance, width, layerShift);

    float sideDistance = channelDistance(rough, vec2(1.25f, 0.8f), tf3d_shape_seed(u_Seed, 8));
    float reach        = 1.0f - tf3d_shape_smootherstep(width, width + 0.95f, mainDistance);
    float sideCut      = (1.0f - canyonWall(sideDistance, width * 0.5f, layerShift)) * 0.75f * reach;

    float cut    = tf3d_shape_smax(mainCut, sideCut, 0.12f) - 0.03f * (1.0f - abs(mainCut - sideCut));
    float height = mix(plateau, floorHeight, clamp(cut, 0.0f, 1.0f) * clamp(u_Depth, 0.0f, 1.0f));
    return clamp(height, 0.0f, 1.0f) * clamp(u_Strength, 0.0f, 4.0f);
}
