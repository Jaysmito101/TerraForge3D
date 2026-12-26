#include "common/noise_2d.glsl"
#include "common/base_shape_helpers.glsl"
#include "common/base_shape_terrain_helpers.glsl"

float evaluateBaseShape(vec2 uv, vec3 seed)
{
    float radius            = tf3d_shape_positive(u_Radius, 0.05f);
    float mountainFalloff   = tf3d_shape_positive(u_MountainFalloff, 0.01f);
    float distortionScale   = tf3d_shape_positive(u_DistortionScale, 0.001f);
    float outsideNoiseScale = tf3d_shape_positive(u_OutsideNoiseScale, 0.001f);
    vec2 offset             = clamp(u_Offset, vec2(-10000.0f), vec2(10000.0f));
    vec2 seedOffset         = tf3d_shape_seed_offset(u_Seed) * vec2(0.173f, 0.317f);
    uv                      = uv * 2.0f - vec2(1.0f) + offset;

    float distortionAmount = clamp(u_Distortion, 0.0f, 0.5f);
    float distortion       = tf3d_fbm2(uv * distortionScale + seedOffset) * distortionAmount * radius * 0.35f;
    float r                = length(uv) + distortion;
    float craterSize       = clamp(abs(u_CraterRadius) * 0.3f, 0.0f, 0.95f);
    float craterRadius     = max(radius * craterSize, 0.001f);
    float craterDepth      = clamp(u_CraterDepth, 0.0f, 4.0f);
    float mountainOuter    = (radius + mountainFalloff) * 1.08f;
    float height           = clamp(u_Height, 0.0f, 4.0f);

    float footNoise = tf3d_shape_edge_noise(uv * distortionScale + seedOffset + vec2(4.1f, -7.3f));
    float rimNoise  = tf3d_shape_edge_noise(uv * distortionScale * 1.5f + seedOffset + vec2(-6.7f, 2.9f)) + 0.3f * tf3d_shape_edge_noise(uv * distortionScale * 5.0f + seedOffset + vec2(8.9f, 1.3f));
    float coneR     = r + footNoise * distortionAmount * 1.6f * radius * smoothstep(0.0f, mountainOuter, r);
    float craterR   = max(r + rimNoise * distortionAmount * 2.5f * craterRadius, 0.0f);

    float craterAmount = step(0.001f, craterSize) * clamp(craterDepth * 4.0f, 0.0f, 1.0f);
    float rimHeight    = height * (1.0f - tf3d_shape_smootherstep(craterRadius * 0.5f, mountainOuter, craterRadius));

    float coneInner = mix(craterRadius * 0.5f, -0.35f * mountainOuter, craterAmount);
    float cone      = rimHeight * (1.0f - tf3d_shape_smootherstep(coneInner, mountainOuter, coneR)) / (1.0f - tf3d_shape_smootherstep(coneInner, mountainOuter, craterRadius));

    float bowlX    = craterR / craterRadius;
    float bowl     = rimHeight * (1.0f - 0.3f * craterDepth * (1.0f - bowlX * bowlX));
    float cratered = tf3d_shape_smin_cubic(cone, bowl, 0.08f * height);
    float ns       = mix(cone, cratered, craterAmount);

    float outsideMask = tf3d_shape_smootherstep(craterRadius, mountainOuter, coneR);
    ns += tf3d_snoise2(uv * outsideNoiseScale + seedOffset) * 0.2f * clamp(u_OutsideNoise, 0.0f, 1.0f) * outsideMask;
    return ns * clamp(u_Strength, 0.0f, 4.0f);
}
