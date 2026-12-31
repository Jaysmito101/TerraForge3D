#include "scale.glsl"
#include "common/hash.glsl"

layout(binding = 0) uniform sampler2D u_Bed;

uniform int u_Step;

vec2 bedAt(ivec2 p)
{
    return texelFetch(u_Bed, p, 0).rg;
}

float elevation(ivec2 p)
{
    return texelFetch(u_Bed, p, 0).r;
}

vec4 packBed(float bed, float original)
{
    return vec4(max(bed, min(original, 0.0f)), original, 0.0f, 0.0f);
}

float curvature(ivec2 p, float bed)
{
    return elevation(bounded(p + ivec2(1, 0))) + elevation(bounded(p - ivec2(1, 0))) + elevation(bounded(p + ivec2(0, 1))) + elevation(bounded(p - ivec2(0, 1))) - 4.0f * bed;
}

int contactSpacing(int tick)
{
    int levels = max(findMSB(u_Resolution) - 6, 1);
    return max(u_Resolution >> (7 + tick % levels), 1);
}
