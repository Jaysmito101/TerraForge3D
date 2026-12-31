#version 430 core

// Joins each wet cell with its wet neighbors. The loops here cross any
// distance, so one pass is enough for every shape of coast.
layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

#include "../common/bed.glsl"
#include "group.glsl"

uniform float u_Relief;
uniform float u_SeaLevel;

// the other four neighbors join from their side
const ivec2 EARLIER[4] = ivec2[4](ivec2(-1, 0), ivec2(-1, -1), ivec2(0, -1), ivec2(1, -1));

void join(uint a, uint b)
{
    for (;;) {
        a = findGroup(a);
        b = findGroup(b);
        if (a == b) {
            return;
        }
        uint high     = max(a, b);
        uint low      = min(a, b);
        uint previous = imageAtomicMin(u_Group, cellOf(high), low);
        if (previous == high) {
            return;
        }
        // another cell joined this group first
        a = previous;
        b = low;
    }
}

void main()
{
    ivec2 p     = ivec2(gl_GlobalInvocationID.xy);
    float level = u_SeaLevel * u_Relief;
    if (!inGrid(p) || elevation(p) >= level) {
        return;
    }
    for (int i = 0; i < 4; ++i) {
        ivec2 q = p + EARLIER[i];
        if (inGrid(q) && elevation(q) < level) {
            join(numberOf(p), numberOf(q));
        }
    }
}
