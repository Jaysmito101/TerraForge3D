#version 430 core

// Gives every cell its own number. Water on the terrain border is open sea.
layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

#include "../common/bed.glsl"
#include "group.glsl"

uniform float u_Relief;
uniform float u_SeaLevel;

void main()
{
    ivec2 p = ivec2(gl_GlobalInvocationID.xy);
    if (!inGrid(p)) {
        return;
    }
    bool border = any(equal(p, ivec2(0))) || any(equal(p, ivec2(u_Resolution - 1)));
    bool wet    = elevation(p) < u_SeaLevel * u_Relief;
    imageStore(u_Group, p, uvec4(border && wet ? OPEN_SEA : numberOf(p)));
}
