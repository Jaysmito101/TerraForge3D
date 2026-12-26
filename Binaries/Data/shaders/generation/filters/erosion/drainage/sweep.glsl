#version 430 core

// fill pits along each row and column
layout(local_size_x = 256, local_size_y = 1, local_size_z = 1) in;

#include "../common/scale.glsl"
#include "spill.glsl"

layout(binding = 0) uniform sampler2D u_Bed;
layout(r32f, binding = 0) uniform image2D u_Spill;

uniform int u_Repeat;

void main()
{
    int line = int(gl_GlobalInvocationID.x);
    if (line >= u_Resolution) {
        return;
    }
    bool horizontal = (u_Repeat & 1) != 0;
    ivec2 direction = horizontal ? ivec2(1, 0) : ivec2(0, 1);
    ivec2 start     = horizontal ? ivec2(0, line) : ivec2(line, 0);
    ivec2 end       = start + direction * (u_Resolution - 1);
    bool border     = line == 0 || line == u_Resolution - 1;

    // Water leaves over every edge, so the level outside is below any bed.
    float level = -1.0e6f;
    for (int i = 0; i < u_Resolution; ++i) {
        ivec2 p   = start + direction * i;
        float bed = texelFetch(u_Bed, p, 0).r;
        level += spillRise(level, bed);
        // first round starts over
        if (u_Repeat > 0) {
            level = min(level, imageLoad(u_Spill, p).r);
        }
        level = border ? bed : max(level, bed);
        imageStore(u_Spill, p, vec4(level));
    }
    level = -1.0e6f;
    for (int i = 0; i < u_Resolution; ++i) {
        ivec2 p   = end - direction * i;
        float bed = texelFetch(u_Bed, p, 0).r;
        level     = max(min(level + spillRise(level, bed), imageLoad(u_Spill, p).r), bed);
        imageStore(u_Spill, p, vec4(level));
    }
}
