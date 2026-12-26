#include "common/noise_2d.glsl"
#include "common/base_shape_helpers.glsl"
#include "common/base_shape_terrain_helpers.glsl"

float slopeSource(vec2 p, float density)
{
    float hills = tf3d_shape_eroded_fbm(p, density, 5, 2.0f, 0.36f, 0.8f, tf3d_shape_seed(u_Seed, 1));
    return 0.5f + 0.5f * hills / sqrt(0.22f + hills * hills) * 1.05f;
}

float evaluateBaseShape(vec2 uv, vec3 seed)
{
    float scale     = tf3d_shape_positive(u_Scale, 0.001f);
    float frequency = 0.8f * tf3d_shape_positive(u_NoiseFrequency, 0.0001f) / 0.15f;
    vec2 p          = tf3d_shape_domain(uv, scale, u_Rotation, u_Offset) * frequency;
    float density   = 2.0f * scale * frequency;
    p               = tf3d_shape_user_warp(p, tf3d_shape_seed(u_Seed, 0));

    float levels = float(clamp(u_Levels, 2, 32));
    float texel  = density / float(u_Resolution);
    float source = slopeSource(p, density);
    vec2 change  = vec2(slopeSource(p + vec2(texel, 0.0f), density), slopeSource(p + vec2(0.0f, texel), density)) - vec2(source);

    float detail          = tf3d_shape_fbm(p * 3.0f, density * 3.0f, 8, 2.0f, 0.5f, tf3d_shape_seed(u_Seed, 2));
    float noiseStrength   = clamp(u_NoiseStrength, 0.0f, 1.0f);
    float levelCoordinate = clamp(source, 0.0f, 1.0f) * levels + detail * noiseStrength * 0.6f;

    float smoothness = clamp(u_Smoothness, 0.001f, 1.0f);
    float riser      = clamp(max(0.5f * smoothness, 1.5f * length(change) * levels), 0.002f, 0.5f);
    float phase      = fract(levelCoordinate);
    float stepUp     = tf3d_shape_smoothstep(0.5f - riser, 0.5f + riser, phase);
    float terrace    = (floor(levelCoordinate) + mix(stepUp, phase, 0.10f)) / levels;
    terrace += detail * noiseStrength * 0.02f;
    return clamp(terrace, -0.2f, 1.2f) * clamp(u_Strength, 0.0f, 4.0f);
}
