#include "common/noise_2d.glsl"
#include "common/base_shape_helpers.glsl"

float evaluateBaseShape(vec2 uv, vec3 seed)
{
    float scale = tf3d_shape_positive(u_Scale, 0.001);
    vec3 offset = clamp(u_Offset, vec3(-10000.0), vec3(10000.0));
    seed        = (seed + offset) * scale + vec3(tf3d_shape_seed_offset(u_Seed));
    float n     = 0.0f;
    int levels  = clamp(u_Levels, 0, 6);
    for (int i = 0; i < levels; i++) {
        seed = vec3(tf3d_snoise2(seed.xy + vec2(seed.z)),
                    tf3d_snoise2(seed.xy + vec2(1.0f, 2.0f + seed.z)),
                    tf3d_snoise2(seed.xy + vec2(3.0f, 4.0f + seed.z)));
    }
    n = clamp(tf3d_snoise2(seed.xy + vec2(seed.z)), -1.0f, 1.0f);
    if (u_AbsoluteValue != 0)
        n = abs(n);
    if (u_SquareValue != 0)
        n = n * n;
    return n * clamp(u_Strength, -4.0f, 4.0f);
}
