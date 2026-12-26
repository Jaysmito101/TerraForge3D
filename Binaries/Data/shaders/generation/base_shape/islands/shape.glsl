#include "common/noise_2d.glsl"
#include "common/base_shape_helpers.glsl"
#include "common/base_shape_terrain_helpers.glsl"

#define COVERAGE_SINGLE      0
#define COVERAGE_ARCHIPELAGO 1

float evaluateBaseShape(vec2 uv, vec3 seed)
{
    vec2 p           = tf3d_shape_domain(uv, 1.0f, u_Rotation, u_Offset);
    float frequency  = 0.2f * tf3d_shape_positive(u_TerrainScale, 0.01f) * tf3d_shape_positive(u_NoiseFrequency, 0.0001f) / 0.15f;
    vec2 q           = tf3d_shape_user_warp(p * frequency, tf3d_shape_seed(u_Seed, 0));
    float density    = 2.0f * frequency;
    int octaves      = clamp(u_TerrainOctaves, 1, 16);
    float lacunarity = clamp(u_TerrainLacunarity, 1.0f, 4.0f);
    float gain       = clamp(u_TerrainPersistence, 0.0f, 0.95f);

    float coverage  = tf3d_shape_positive(u_BeachCoverage, 0.05f);
    float coastSeed = tf3d_shape_seed(u_Seed, 1);
    float broad     = tf3d_shape_fbm(q * 0.55f, density * 0.55f, 2, 2.0f, 0.4f, coastSeed);
    float coast     = tf3d_shape_fbm(q, density, octaves, lacunarity, gain, coastSeed + 5.0f);
    float inland;
    if (u_CoverageMode == COVERAGE_ARCHIPELAGO) {
        float groups = tf3d_shape_noise(p * 1.5f, tf3d_shape_seed(u_Seed, 2));
        inland       = 0.80f * groups + 0.45f * broad + 0.55f * (coverage - 1.0f) - 0.12f;
    } else {
        inland = 0.85f - 1.05f * length(p) / coverage + 0.62f * broad;
    }

    float forestStart   = 0.75f * (1.0f - clamp(u_ForestCoverage, 0.0f, 1.0f));
    float mountainStart = forestStart + 0.08f + 0.65f * (1.0f - clamp(u_MountainCoverage, 0.0f, 1.0f));

    float shore       = inland + 0.32f * coast;
    float beachWidth  = mix(0.90f, 0.20f, clamp(u_BeachSteepness, 0.0f, 1.0f));
    float forestWidth = mix(0.95f, 0.22f, clamp(u_ForestSteepness, 0.0f, 1.0f));
    float beach       = tf3d_shape_smootherstep(0.0f, beachWidth, shore);
    float forest      = tf3d_shape_smootherstep(forestStart, forestStart + forestWidth, inland + 0.08f * coast);
    float mountain    = tf3d_shape_smoothstep(mountainStart, mountainStart + 0.80f, inland);

    float hills  = 0.5f + 0.5f * tf3d_shape_eroded_fbm(q * 1.5f, density * 1.5f, octaves, lacunarity, gain, 1.0f, tf3d_shape_seed(u_Seed, 3));
    vec2 bent    = q + 0.14f * tf3d_shape_noise_vec2(q * 1.1f, tf3d_shape_seed(u_Seed, 4));
    float ridges = tf3d_shape_ridged(bent * 0.95f, density * 0.95f, octaves, lacunarity, gain, tf3d_shape_seed(u_Seed, 5));

    float seabed = -0.10f * tf3d_shape_smootherstep(0.0f, 1.1f, -shore);
    return seabed + beach * clamp(u_BeachHeight, -2.0f, 2.0f) + forest * clamp(u_ForestHeight, -2.0f, 2.0f) * (0.5f + hills) + mountain * clamp(u_MountainHeight, -2.0f, 2.0f) * (0.10f + 0.95f * ridges);
}
