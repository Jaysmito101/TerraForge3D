#version 430 core

layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

#include "../common/scale.glsl"
#include "../common/noise.glsl"

layout(r16f, binding = 0) writeonly uniform image2D u_Weakness;

void main()
{
    ivec2 p = ivec2(gl_GlobalInvocationID.xy);
    if (inGrid(p)) {
        vec2 uv = (vec2(p) + 0.5f) / float(u_Resolution);
        imageStore(u_Weakness, p, vec4(1.0f + 0.52f * tf3d_simplex2_raw(uv * 5.0f, noiseSeed() + 4.0f)));
    }
}
