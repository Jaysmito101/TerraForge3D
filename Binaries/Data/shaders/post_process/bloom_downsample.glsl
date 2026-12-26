#version 430 core

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(binding = 0, rgba16f) writeonly uniform image2D u_Output;

uniform sampler2D u_Source;
uniform int u_SourceLevel;
uniform bool u_SuppressFireflies;

#include "common/color.glsl"

vec4 Weighted(vec3 color, float weight)
{
    if (u_SuppressFireflies)
        weight /= 1.0 + tf3d_luminance(color);
    return vec4(color, 1.0) * weight;
}

vec3 Tap(vec2 uv)
{
    vec3 color = textureLod(u_Source, uv, float(u_SourceLevel)).rgb;
    return any(isnan(color)) || any(isinf(color)) ? vec3(0.0) : color;
}

void main()
{
    ivec2 coordinate = ivec2(gl_GlobalInvocationID.xy);
    ivec2 size       = imageSize(u_Output);
    if (any(greaterThanEqual(coordinate, size)))
        return;

    vec2 uv    = (vec2(coordinate) + 0.5) / vec2(size);
    vec2 texel = 1.0 / vec2(textureSize(u_Source, u_SourceLevel));
    vec3 grid[9];
    for (int y = 0; y < 3; ++y)
        for (int x = 0; x < 3; ++x)
            grid[y * 3 + x] = Tap(uv + vec2(x - 1, y - 1) * 2.0 * texel);
    vec3 inner = 0.25 * (Tap(uv + vec2(-1.0, -1.0) * texel) + Tap(uv + vec2(1.0, -1.0) * texel) +
                         Tap(uv + vec2(-1.0, 1.0) * texel) + Tap(uv + vec2(1.0, 1.0) * texel));

    vec4 sum = Weighted(inner, 0.5);
    sum += Weighted(0.25 * (grid[0] + grid[1] + grid[3] + grid[4]), 0.125);
    sum += Weighted(0.25 * (grid[1] + grid[2] + grid[4] + grid[5]), 0.125);
    sum += Weighted(0.25 * (grid[3] + grid[4] + grid[6] + grid[7]), 0.125);
    sum += Weighted(0.25 * (grid[4] + grid[5] + grid[7] + grid[8]), 0.125);
    imageStore(u_Output, coordinate, vec4(sum.rgb / sum.a, 1.0));
}
