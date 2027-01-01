#version 430 core

layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

#include "sculpt.glsl"

uniform float u_LayerSpacing;
uniform float u_LayerWarp;
uniform float u_RiserWidth;

void main()
{
    ivec2 p = ivec2(gl_GlobalInvocationID.xy);
    if (p.x >= u_Resolution || p.y >= u_Resolution) {
        return;
    }
    float bed  = elevation(p);
    float warp = u_LayerWarp * tf3d_simplex2_raw(terrainUv(p) * 3.5f, noiseSeed());
    // position inside the rock layer
    float layer = fract(bed / u_LayerSpacing + warp);
    carve(p, bed, u_LayerSpacing * max(0.0f, layer - smoothstep(1.0f - u_RiserWidth, 1.0f, layer)));
}
