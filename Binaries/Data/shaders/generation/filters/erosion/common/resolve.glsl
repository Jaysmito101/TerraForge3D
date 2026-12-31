#version 430 core

layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

#include "../../common/field_statistics.glsl"

layout(binding = 0) uniform sampler2D u_Input;
layout(binding = 1) uniform sampler2D u_Bed;
layout(TF3D_FIELD_FORMAT, binding = 0) writeonly uniform image2D u_Output;

uniform int u_Resolution;
uniform int u_TerrainResolution;
uniform float u_Relief;

vec2 bedAt(vec2 uv)
{
    return textureLod(u_Bed, uv, 0.0f).rg;
}

vec2 smoothBed(vec2 uv)
{
    vec2 position = uv * float(u_Resolution) - 0.5f;
    vec2 cell     = floor(position);
    vec2 f        = position - cell;
    vec2 f2       = f * f;
    vec2 f3       = f2 * f;
    vec2 w0       = (1.0f - f) * (1.0f - f) * (1.0f - f) / 6.0f;
    vec2 w1       = (4.0f - 6.0f * f2 + 3.0f * f3) / 6.0f;
    vec2 w3       = f3 / 6.0f;
    vec2 near     = w0 + w1;
    vec2 far      = 1.0f - near;
    vec2 a        = (cell - 0.5f + w1 / near) / float(u_Resolution);
    vec2 b        = (cell + 1.5f + w3 / far) / float(u_Resolution);
    return near.y * (near.x * bedAt(vec2(a.x, a.y)) + far.x * bedAt(vec2(b.x, a.y))) + far.y * (near.x * bedAt(vec2(a.x, b.y)) + far.x * bedAt(vec2(b.x, b.y)));
}

float survivingDetail(vec2 uv)
{
    vec2 taps[25];
    for (int i = 0; i < 25; ++i) {
        taps[i] = bedAt(uv + vec2(i % 5 - 2, i / 5 - 2) / float(u_Resolution));
    }
    vec2 energy = vec2(0.0f);
    for (int y = 1; y < 4; ++y) {
        for (int x = 1; x < 4; ++x) {
            int i          = y * 5 + x;
            vec2 curvature = taps[i - 1] + taps[i + 1] + taps[i - 5] + taps[i + 5] - 4.0f * taps[i];
            energy += curvature * curvature;
        }
    }
    const float FLAT = 1e-12f;
    return min(sqrt((energy.r + FLAT) / (energy.g + FLAT)), 1.0f);
}

void main()
{
    ivec2 p = ivec2(gl_GlobalInvocationID.xy);
    if (p.x >= u_TerrainResolution || p.y >= u_TerrainResolution) {
        return;
    }
    float metresToHeight = max(tf3dFieldFullRange(), 0.00001f) / u_Relief;
    float height         = texelFetch(u_Input, p, 0).r;
    if (u_Resolution == u_TerrainResolution) {
        vec2 bed = texelFetch(u_Bed, p, 0).rg;
        height += (bed.r - bed.g) * metresToHeight;
    } else {
        vec2 uv      = (vec2(p) + 0.5f) / float(u_TerrainResolution);
        vec2 bed     = smoothBed(uv);
        float detail = height - (tf3dFieldMinimum() + bed.g * metresToHeight);
        height += (bed.r - bed.g) * metresToHeight - (1.0f - survivingDetail(uv)) * detail;
    }
    imageStore(u_Output, p, vec4(height, 0.0f, 0.0f, 0.0f));
}
