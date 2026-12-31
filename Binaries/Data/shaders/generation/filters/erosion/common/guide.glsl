#version 430 core

layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

#include "scale.glsl"

layout(binding = 0) uniform sampler2D u_Guide;
layout(r16f, binding = 0) writeonly uniform image2D u_Weight;

uniform int u_TerrainResolution;
uniform bool u_UseGuide;
uniform bool u_InvertGuide;

void main()
{
    ivec2 p = ivec2(gl_GlobalInvocationID.xy);
    if (!inGrid(p)) {
        return;
    }
    if (!u_UseGuide) {
        imageStore(u_Weight, p, vec4(1.0f, 0.0f, 0.0f, 0.0f));
        return;
    }

    // average the mask under this cell
    ivec2 first = p * u_TerrainResolution / u_Resolution;
    ivec2 last  = max((p + 1) * u_TerrainResolution / u_Resolution, first + 1);
    float sum   = 0.0f;
    for (int y = first.y; y < last.y; ++y) {
        for (int x = first.x; x < last.x; ++x) {
            sum += texelFetch(u_Guide, ivec2(x, y), 0).r;
        }
    }
    ivec2 size   = last - first;
    float weight = clamp(sum / float(size.x * size.y), 0.0f, 1.0f);
    imageStore(u_Weight, p, vec4(u_InvertGuide ? 1.0f - weight : weight, 0.0f, 0.0f, 0.0f));
}
