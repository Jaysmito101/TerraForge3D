#include "common/noise_2d.glsl"
#include "common/base_shape_helpers.glsl"
#include "common/base_shape_terrain_helpers.glsl"

struct Plate {
    float edgeDistance;
    vec3 random;
};

vec3 platePoint(ivec3 cell, float jitter, int seed)
{
    return vec3(cell) + vec3(0.5f) + (tf3d_hash_cell(cell, seed) - vec3(0.5f)) * 2.0f * jitter;
}

Plate findPlate(vec3 position, float rounding)
{
    int seed              = u_Seed ^ (u_NoiseSeed * 7919);
    float jitter          = clamp(abs(u_CrackShapeDistortion), 0.0f, 0.45f);
    ivec3 base            = ivec3(floor(position));
    ivec3 nearestCell     = base;
    vec3 nearest          = vec3(0.0f);
    float nearestDistance = 1.0e6f;
    for (int z = -1; z <= 1; ++z)
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x) {
                ivec3 cell    = base + ivec3(x, y, z);
                vec3 delta    = platePoint(cell, jitter, seed) - position;
                float squared = dot(delta, delta);
                if (squared < nearestDistance) {
                    nearestDistance = squared;
                    nearest         = delta;
                    nearestCell     = cell;
                }
            }

    float edgeDistance = 1.0e6f;
    for (int z = -2; z <= 2; ++z)
        for (int y = -2; y <= 2; ++y)
            for (int x = -2; x <= 2; ++x) {
                if (x == 0 && y == 0 && z == 0)
                    continue;
                vec3 delta     = platePoint(nearestCell + ivec3(x, y, z), jitter, seed) - position;
                vec3 between   = delta - nearest;
                float span     = u_UseSeedTexture ? length(between) : length(between.xy);
                float boundary = dot(0.5f * (delta + nearest), between) / max(span, 0.0001f);
                edgeDistance   = tf3d_shape_smin(edgeDistance, boundary, rounding);
            }

    Plate plate;
    plate.edgeDistance = max(edgeDistance, 0.0f);
    plate.random       = tf3d_hash_cell(nearestCell, seed + 101);
    return plate;
}

float evaluateBaseShape(vec2 uv, vec3 seed)
{
    float scale   = tf3d_shape_positive(u_Scale, 0.001f);
    float detail  = tf3d_shape_positive(u_NoiseFrequency, 0.0001f) / 0.15f;
    vec3 domain   = seed * scale + clamp(u_Offset, vec3(-10000.0f), vec3(10000.0f)) + vec3(0.0f, 0.0f, 0.5f);
    float density = 2.0f * scale;
    vec2 surface  = tf3d_shape_user_warp(domain.xy + vec2(domain.z) * 0.37f, tf3d_shape_seed(u_Seed, 0));

    float noiseStrength = clamp(u_NoiseStrength, 0.0f, 4.0f);
    domain.xy += noiseStrength * (0.05f * tf3d_shape_noise_vec2(surface * 2.4f * detail, tf3d_shape_seed(u_Seed, 1)) + 0.018f * tf3d_shape_noise_vec2(surface * 8.0f * detail, tf3d_shape_seed(u_Seed, 2)) * tf3d_shape_octave_weight(density * 8.0f * detail));

    float smoothness = clamp(abs(u_Smoothness), 0.001f, 1.0f);
    float crackWidth = max(clamp(abs(u_CrackWidth), 0.005f, 0.5f), 5.0f * density / float(u_Resolution));
    Plate plate      = findPlate(domain, 0.02f + 0.25f * smoothness);
    float edge       = plate.edgeDistance;
    if (u_SquareValue != 0)
        edge *= edge * 2.0f;

    float lowHeight  = clamp(min(u_MinMaxHeight.x, u_MinMaxHeight.y), 0.0f, 4.0f);
    float highHeight = clamp(max(u_MinMaxHeight.x, u_MinMaxHeight.y), lowHeight, 4.0f);
    float range      = highHeight - lowHeight;
    float rise       = max(edge - 0.18f * crackWidth, 0.0f);
    float dome       = range * (1.0f - exp(-rise * clamp(u_Strength, 0.0f, 4.0f) / max(range, 0.001f) * mix(1.6f, 0.5f, smoothness)));
    float wall       = tf3d_shape_smootherstep(0.12f * crackWidth, crackWidth, edge);

    float lift    = plate.random.x * range * 0.5f * clamp(u_RandomHeights, 0.0f, 8.0f);
    float texture = tf3d_shape_eroded_fbm(surface * 1.7f * detail, density * 1.7f * detail, 9, 2.0f, 0.5f, 1.0f, tf3d_shape_seed(u_Seed, 3));
    float height  = lowHeight + (dome + lift) * wall;
    return height + texture * 0.022f * noiseStrength * mix(0.35f, 1.0f, wall);
}
