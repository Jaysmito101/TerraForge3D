#version 430 core

layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

#include "../common/bed.glsl"

// Zero marks water connected to the open sea. Lakes keep other numbers.
layout(binding = 1) uniform usampler2D u_Group;
layout(rg32f, binding = 0) writeonly uniform image2D u_NextBed;

uniform float u_Relief;
uniform float u_SeaLevel;
uniform float u_WaveStrength;

float waveExposure(ivec2 p, float level)
{
    int stride     = strideFor(128);
    float exposure = 0.0f;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            if (x == 0 && y == 0) {
                continue;
            }
            float energy = 1.0f;
            for (int i = 1; i <= 4; i *= 2) {
                ivec2 q     = bounded(p + ivec2(x, y) * (stride * i));
                float depth = level - elevation(q);
                if (depth <= 0.0f || texelFetch(u_Group, q, 0).r != 0u) {
                    energy = 0.0f;
                    break;
                }
                energy *= mix(0.32f, 1.0f, smoothstep(0.0f, 0.065f, depth));
            }
            exposure = max(exposure, energy);
        }
    }
    return exposure;
}

void main()
{
    ivec2 p = ivec2(gl_GlobalInvocationID.xy);
    if (!inGrid(p)) {
        return;
    }
    vec2 here      = bedAt(p);
    float level    = u_SeaLevel * u_Relief;
    float relative = here.r - level;
    float net      = 0.0f;

    // waves only cut near sea level
    if (relative > -0.055f && relative < 0.18f) {
        float impact   = smoothstep(-0.055f, -0.008f, relative) * (1.0f - smoothstep(0.022f, 0.18f, relative));
        float exposure = max(waveExposure(p, level) - 0.075f, 0.0f);
        net = -min(relative + 0.055f, 0.0028f * u_WaveStrength * impact * exposure);
    }
    imageStore(u_NextBed, p, packBed(here.r + net, here.g));
}
