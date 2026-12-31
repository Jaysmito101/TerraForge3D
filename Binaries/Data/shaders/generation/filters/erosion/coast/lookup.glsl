#version 430 core

// Replaces each number with the final one of its group.
layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

#include "../common/scale.glsl"
#include "group.glsl"

void main()
{
    ivec2 p = ivec2(gl_GlobalInvocationID.xy);
    if (!inGrid(p)) {
        return;
    }
    imageStore(u_Group, p, uvec4(findGroup(numberOf(p))));
}
