#version 430 core

layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

#include "../common/bed.glsl"
#include "../common/layer_flow.glsl"

layout(binding = 1) uniform sampler2D u_Layer;
layout(binding = 2) uniform sampler2D u_Weakness;
layout(binding = 3) uniform sampler2D u_Source;
layout(rg32f, binding = 0) writeonly uniform image2D u_NextBed;
layout(r32f, binding = 1) writeonly uniform image2D u_NextLayer;

uniform float u_StormStrength;
uniform float u_SoilDepth;
uniform int u_Seed;

void main()
{
    ivec2 p = ivec2(gl_GlobalInvocationID.xy);
    if (!inGrid(p)) {
        return;
    }
    vec2 here      = bedAt(p);
    float layer    = texelFetch(u_Layer, p, 0).r;
    int span       = strideFor(128);
    int stride     = layerStride(span, u_Seed);
    float inflow   = 0.0f;
    float outflow  = 0.0f;
    float steepest = 0.0f;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            ivec2 q = p + ivec2(x, y) * stride;
            if ((x == 0 && y == 0) || !inGrid(q)) {
                continue;
            }
            float drop  = here.r - elevation(q);
            float slope = abs(drop) / (length(vec2(x, y)) * float(stride) * cellSize());
            float donor = drop > 0.0f ? layer : texelFetch(u_Layer, q, 0).r;
            float flux  = min(0.11f * donor * smoothstep(0.065f, 0.39f, slope), 0.10f * min(donor, abs(drop)));
            if (drop > 0.0f) {
                outflow += flux;
                steepest = max(steepest, slope);
            } else {
                inflow += flux;
            }
        }
    }

    float storm       = u_StormStrength * (0.5f + 0.5f * cos(float(u_Step) * 0.05236f));
    float threshold   = texelFetch(u_Weakness, p, 0).r * clamp(0.96f - 0.49f * storm, 0.22f, 0.96f);
    float reachWeight = smoothstep(0.15f, 0.5f, float(stride) / float(span));
    float loose       = max(min(here.r, u_SoilDepth + here.r - here.g) - layer, 0.0f);
    float released    = min(loose, 0.006f * reachWeight * smoothstep(0.0f, 0.48f, steepest - threshold));
    released *= texelFetch(u_Source, p, 0).r;
    float settling  = mix(0.42f, 0.008f, smoothstep(0.04f, 0.32f, steepest));
    float bed       = here.r + inflow - outflow;
    float nextLayer = max(min(bed, (layer + inflow - outflow) * (1.0f - settling) + released), 0.0f);
    imageStore(u_NextLayer, p, vec4(nextLayer));
    imageStore(u_NextBed, p, packBed(bed, here.g));
}
