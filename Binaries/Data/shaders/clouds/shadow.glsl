#version 430 core

layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

layout(binding = 0, rgba16f) writeonly uniform image2D u_Output;

uniform vec3 u_ToSun;
uniform float u_HalfSize;

#include "common/cloud_volume.glsl"

const int STEPS           = 24;
const int STEPS_PER_LEVEL = STEPS / 4;

void main()
{
    ivec2 size       = imageSize(u_Output);
    ivec2 coordinate = ivec2(gl_GlobalInvocationID.xy);
    if (any(greaterThanEqual(coordinate, size)))
        return;

    vec2 plane         = ((vec2(coordinate) + 0.5) / vec2(size) * 2.0 - 1.0) * u_HalfSize;
    vec3 origin        = vec3(plane.x, u_CloudBottom, plane.y);
    float rayLength    = (u_CloudTop - u_CloudBottom) / u_ToSun.y;
    float opticalDepth = 0.0;
    vec4 depthAbove    = vec4(0.0);
    for (int index = STEPS - 1; index >= 0; --index) {
        opticalDepth += TF3D_CloudDensity(origin + u_ToSun * rayLength * (float(index) + 0.5) / float(STEPS), false);
        if (index % STEPS_PER_LEVEL == 0)
            depthAbove[index / STEPS_PER_LEVEL] = opticalDepth;
    }
    imageStore(u_Output, coordinate, exp(-depthAbove * rayLength / float(STEPS) * 0.35));
}
