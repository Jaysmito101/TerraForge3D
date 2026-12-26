#include "common/noise_2d.glsl"
#include "common/base_shape_helpers.glsl"
#include "common/base_shape_terrain_helpers.glsl"

float evaluateBaseShape(vec2 uv, vec3 seed)
{
    uv = tf3d_shape_rotate(2.0f * uv - vec2(1.0f), u_Rotation);

    float thickness        = tf3d_shape_positive(u_Thickness, 0.001f);
    float distortionScale  = tf3d_shape_positive(u_DistortionScale, 0.001f);
    float position         = clamp(u_Position, -4.0f, 4.0f);
    float distortionAmount = clamp(u_Distortion, 0.0f, 1.0f);
    float distortion       = distortionAmount * tf3d_fbm2(uv * distortionScale);
    float x                = (1.0f - uv.x - position - distortion) / thickness;

    float foot = -0.30f + 1.2f * distortionAmount * tf3d_shape_edge_noise(uv * distortionScale + vec2(3.7f, 9.2f));
    float top  = 1.15f + 1.0f * distortionAmount * tf3d_shape_edge_noise(uv * distortionScale + vec2(-8.3f, 5.1f));
    float ns   = tf3d_shape_smootherstep(foot, max(top, foot + 0.5f), x);
    ns += tf3d_fbm2(uv + vec2(1.0f, 2.0f)) * clamp(u_Noise, 0.0f, 1.0f);
    return ns * clamp(u_Strength, -4.0f, 4.0f);
}
