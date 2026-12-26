#include "common/noise_2d.glsl"
#include "common/base_shape_helpers.glsl"
#include "common/base_shape_terrain_helpers.glsl"

float evaluateBaseShape(vec2 uv, vec3 seed)
{
    vec2 position = clamp(u_Position, vec2(-1.0f), vec2(1.0f));
    vec2 p        = tf3d_shape_rotate(uv * 2.0f - vec2(1.0f) - position, u_Rotation);
    float radius  = tf3d_shape_positive(u_Radius, 0.03f);
    float detail  = tf3d_shape_positive(u_NoiseFrequency, 0.0001f) / 0.15f;

    vec2 q           = p / radius;
    float density    = 2.0f / radius;
    vec2 warped      = tf3d_shape_user_warp(q, tf3d_shape_seed(u_Seed, 0));
    float largeNoise = tf3d_shape_noise(warped * 0.9f * detail, tf3d_shape_seed(u_Seed, 1));
    float smallNoise = tf3d_shape_fbm(warped * 2.6f * detail, density * 2.6f * detail, 7, 2.0f, 0.44f, tf3d_shape_seed(u_Seed, 2));

    float distanceToCentre = length(q);
    float outline          = largeNoise * clamp(u_LargeDistortion, 0.0f, 1.0f) * 0.55f + smallNoise * clamp(u_SmallDistortion, 0.0f, 1.0f) * 0.28f;
    float r                = max(distanceToCentre + outline * tf3d_shape_smootherstep(0.1f, 1.0f, distanceToCentre), 0.0f);

    float depth        = clamp(u_Depth, 0.0f, 2.0f);
    float rimHeight    = clamp(u_Height, 0.0f, 2.0f);
    float innerFalloff = clamp(u_InnerFalloff, 0.0f, 0.97f);
    float outerFalloff = clamp(abs(u_OuterFalloff), 0.01f, 1.0f);

    float wall         = max((r - innerFalloff) / (1.0f - innerFalloff), 0.0f);
    float bowl         = -depth + (depth + rimHeight) * wall * wall * (0.65f + 0.35f * wall);
    float blanketReach = 0.06f + 1.35f * outerFalloff;
    float fall         = clamp(1.0f - (r - 1.0f) / blanketReach, 0.0f, 2.0f);
    float blanket      = rimHeight * fall * fall * fall;
    float height       = tf3d_shape_smin_cubic(bowl, blanket, 0.10f * (depth + rimHeight) + 0.001f);

    float inside     = 1.0f - tf3d_shape_smootherstep(0.85f, 1.05f, r);
    float peakRadius = length(q + 0.16f * tf3d_shape_noise_vec2(q * 2.3f, tf3d_shape_seed(u_Seed, 3))) / 0.34f;
    float peak       = exp(-peakRadius * peakRadius * 1.6f) * (0.8f + 0.45f * smallNoise);
    height += clamp(u_CentralPeak, 0.0f, 1.0f) * depth * peak;

    vec2 direction = q / max(distanceToCentre, 0.001f);
    float rays     = tf3d_shape_fbm(direction * 4.0f + q * 0.45f, 20.0f, 4, 2.0f, 0.42f, tf3d_shape_seed(u_Seed, 4));
    float outside  = tf3d_shape_smootherstep(0.95f, 1.2f, r);
    height += rimHeight * rays * 0.55f * outside * min(fall * fall, 1.0f);

    float surface = largeNoise * clamp(u_LargeNoise, 0.0f, 1.0f) * 0.06f + smallNoise * clamp(u_SmallNoise, 0.0f, 1.0f) * 0.10f;
    height += surface * (clamp(u_InsideNoise, 0.0f, 1.0f) * inside + clamp(u_OutsideNoise, 0.0f, 1.0f) * outside);
    return height * clamp(u_Strength, 0.0f, 4.0f);
}
