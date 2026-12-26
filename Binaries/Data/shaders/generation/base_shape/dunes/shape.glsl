#include "common/noise_2d.glsl"
#include "common/base_shape_helpers.glsl"
#include "common/base_shape_terrain_helpers.glsl"

float duneProfile(float phase, float softness)
{
    const float CREST = 0.72f;
    float x           = fract(phase);
    float windward    = x / CREST;
    float slipFace    = (1.0f - x) / (1.0f - CREST);
    float height      = max(tf3d_shape_smin(windward, slipFace, softness), 0.0f);
    return mix(height, height * height, 0.8f);
}

float duneTrain(vec2 p, float wavelength, float sinuosity, float softness, float detail, int channel)
{
    float bend  = tf3d_shape_noise(p * vec2(0.45f, 0.75f) * detail, tf3d_shape_seed(u_Seed, channel)) + 0.32f * tf3d_shape_noise(p * vec2(0.9f, 1.9f) * detail, tf3d_shape_seed(u_Seed, channel + 1));
    float phase = p.x / wavelength + bend * sinuosity;
    float size  = 0.5f + 0.5f * tf3d_shape_noise(p * vec2(0.8f, 1.05f) * detail, tf3d_shape_seed(u_Seed, channel + 2));
    return duneProfile(phase, softness) * mix(0.25f, 1.0f, smoothstep(0.1f, 0.8f, size));
}

float evaluateBaseShape(vec2 uv, vec3 seed)
{
    float scale   = tf3d_shape_positive(u_Scale, 0.001f);
    float detail  = tf3d_shape_positive(u_NoiseFrequency, 0.0001f) / 0.15f;
    vec2 p        = tf3d_shape_domain(uv, scale, u_Rotation, u_Offset);
    float density = 2.0f * scale;
    p             = tf3d_shape_user_warp(p, tf3d_shape_seed(u_Seed, 0));

    float distortion      = clamp(u_Distortion, 0.0f, 1.0f);
    float distortionScale = tf3d_shape_positive(u_DistortionScale, 0.001f) / 0.4f;
    float bendDetail      = detail * mix(1.0f, clamp(distortionScale, 0.25f, 4.0f), 0.5f);
    float sinuosity       = 2.2f * distortion / max(bendDetail / detail, 1.0f);
    float softness        = mix(0.03f, 0.9f, clamp(u_Smoothness, 0.001f, 1.0f));

    const float WAVELENGTH = 0.52f;
    float main             = duneTrain(p, WAVELENGTH, sinuosity, softness, bendDetail, 1);
    float crossing         = duneTrain(tf3d_shape_rotate(p, 21.0f) + vec2(3.1f, 1.7f), WAVELENGTH * 1.22f, sinuosity, softness, bendDetail, 5);
    float dunes            = tf3d_shape_smax(main, crossing * 0.7f, 0.12f);

    float small = duneTrain(tf3d_shape_rotate(p, -9.0f), WAVELENGTH * 0.23f, sinuosity * 1.4f, max(softness, 0.35f), bendDetail * 2.2f, 9);
    small *= tf3d_shape_octave_weight(density / (WAVELENGTH * 0.23f) * 2.0f);
    float sheet  = 0.5f + 0.5f * tf3d_shape_fbm(p * 0.6f * detail, density * 0.6f * detail, 3, 2.0f, 0.4f, tf3d_shape_seed(u_Seed, 13));
    float height = 0.42f * dunes + 0.014f * small + 0.30f * sheet;
    return clamp(height, 0.0f, 1.2f) * clamp(u_Strength, 0.0f, 4.0f);
}
