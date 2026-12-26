#include "common/noise_2d.glsl"
#include "common/base_shape_helpers.glsl"
#include "common/base_shape_terrain_helpers.glsl"

float evaluateBaseShape(vec2 uv, vec3 seed)
{
    const float DELTA = 0.03f;
    float scale       = tf3d_shape_positive(u_Scale, 0.001f);
    float frequency   = tf3d_shape_positive(u_NoiseFrequency, 0.0001f) / 0.48f;
    vec2 p            = tf3d_shape_domain(uv, scale, u_Rotation, u_Offset) * frequency;
    float density     = 2.0f * scale * frequency;
    p                 = tf3d_shape_user_warp(p, tf3d_shape_seed(u_Seed, 0));

    float erosion     = clamp(u_Erosion, 0.0f, 1.0f);
    float outlineSeed = tf3d_shape_seed(u_Seed, 1);
    vec2 bent         = p + 0.16f * tf3d_shape_noise_vec2(p * 1.5f, tf3d_shape_seed(u_Seed, 2));
    float threshold   = mix(0.52f, -0.42f, clamp(u_PlateauWidth, 0.05f, 0.95f));
    float outline     = tf3d_shape_fbm(bent * 0.62f, density * 0.62f, 2, 2.0f, 0.35f, outlineSeed) - threshold;
    vec2 gradient     = vec2(
        tf3d_shape_fbm((bent + vec2(DELTA, 0.0f)) * 0.62f, density * 0.62f, 2, 2.0f, 0.35f, outlineSeed),
        tf3d_shape_fbm((bent + vec2(0.0f, DELTA)) * 0.62f, density * 0.62f, 2, 2.0f, 0.35f, outlineSeed));
    gradient   = (gradient - vec2(outline + threshold)) / DELTA;
    float edge = outline / sqrt(dot(gradient, gradient) + 0.03f);

    edge += 0.10f * tf3d_shape_fbm(p * 2.6f, density * 2.6f, 3, 2.0f, 0.5f, tf3d_shape_seed(u_Seed, 3));
    float gullies = tf3d_shape_ridged(p * 2.2f, density * 2.2f, 5, 2.0f, 0.5f, tf3d_shape_seed(u_Seed, 4));
    edge -= 0.42f * erosion * gullies;

    float cliffWidth = mix(0.02f, 0.40f, clamp(u_EdgeSoftness, 0.001f, 1.0f));
    cliffWidth       = max(cliffWidth, 4.0f * density / float(u_Resolution));
    float talusWidth = 0.42f + 0.25f * erosion;
    float talus      = clamp(1.0f + edge / talusWidth, 0.0f, 1.0f);
    talus            = 0.36f * talus * talus;
    float lowerCliff = 0.36f * tf3d_shape_smoothstep(0.0f, cliffWidth, edge);
    float ledge      = 0.09f + 0.04f * tf3d_shape_noise(p * 1.9f, tf3d_shape_seed(u_Seed, 5));
    float upperCliff = 0.28f * tf3d_shape_smoothstep(ledge + cliffWidth * 0.6f, ledge + cliffWidth * 1.4f, edge);

    float plain  = 0.10f + 0.06f * tf3d_shape_eroded_fbm(p * 0.9f, density * 0.9f, 7, 2.0f, 0.42f, 1.0f, tf3d_shape_seed(u_Seed, 6));
    float cap    = 0.035f * tf3d_shape_eroded_fbm(p * 1.4f, density * 1.4f, 6, 2.0f, 0.45f, 1.0f, tf3d_shape_seed(u_Seed, 7));
    float mesa   = talus + lowerCliff + upperCliff;
    float height = plain + (0.86f + cap) * mesa;
    return clamp(height, 0.0f, 1.2f) * clamp(u_Strength, 0.0f, 4.0f);
}
