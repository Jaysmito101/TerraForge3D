#version 430 core

layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

#include "sculpt.glsl"

uniform float u_GrooveSpacing;
uniform float u_GrooveDepth;

void main()
{
    ivec2 p = ivec2(gl_GlobalInvocationID.xy);
    if (p.x >= u_Resolution || p.y >= u_Resolution) {
        return;
    }
    float bed  = elevation(p);
    int reach  = max(u_Resolution / 64, 1);
    vec2 slope = vec2(elevation(p + ivec2(reach, 0)) - elevation(p - ivec2(reach, 0)),
                      elevation(p + ivec2(0, reach)) - elevation(p - ivec2(0, reach))) *
                 float(u_Resolution) / (2.0f * float(reach) * TERRAIN_WIDTH);
    float steepness = length(slope);
    float exposed   = smoothstep(0.09f, 0.55f, steepness);
    float cut       = 0.0f;
    if (exposed > 0.0f) {
        vec2 along = slope / steepness;
        vec2 q     = terrainUv(p) * (32.0f / u_GrooveSpacing);
        float n    = 0.0f;
        // stretch the noise downhill
        for (int i = -3; i <= 3; ++i) {
            n += tf3d_simplex2_raw(q + along * (float(i) * 0.31f), noiseSeed());
        }
        cut = u_GrooveDepth * exposed * (1.0f - smoothstep(0.04f, 1.55f, abs(n)));
    }
    carve(p, bed, cut);
}
