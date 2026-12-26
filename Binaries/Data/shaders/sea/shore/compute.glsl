#version 430 core

layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

layout(binding = 0, rg32f) readonly uniform image2D u_Source;
layout(binding = 1, rg32f) writeonly uniform image2D u_Target;
layout(binding = 2, r16f) writeonly uniform image2D u_Distance;

uniform sampler2D u_HeightPyramid;
uniform float u_SeaLevel;
uniform float u_TerrainWorldSize;
uniform int u_Pass;
uniform int u_Jump;

#include "common/heightfield_pyramid_sampling.glsl"

const int PASS_SEED = 0;
const int PASS_JUMP = 1;
const vec2 NO_LAND  = vec2(-1.0);

void main()
{
    ivec2 size       = imageSize(u_Target);
    ivec2 coordinate = ivec2(gl_GlobalInvocationID.xy);
    if (any(greaterThanEqual(coordinate, size)))
        return;
    vec2 position = vec2(coordinate) + 0.5;

    if (u_Pass == PASS_SEED) {
        bool land = TF3D_SamplePyramidChannel(u_HeightPyramid, position / vec2(size), 0, 2) >= u_SeaLevel;
        imageStore(u_Target, coordinate, vec4(land ? position : NO_LAND, 0.0, 0.0));
        return;
    }

    vec2 best          = NO_LAND;
    float bestDistance = 1e20;
    int reach          = u_Pass == PASS_JUMP ? 1 : 0;
    for (int y = -reach; y <= reach; ++y)
        for (int x = -reach; x <= reach; ++x) {
            ivec2 neighbor = coordinate + ivec2(x, y) * u_Jump;
            if (any(lessThan(neighbor, ivec2(0))) || any(greaterThanEqual(neighbor, size)))
                continue;
            vec2 candidate = imageLoad(u_Source, neighbor).rg;
            if (candidate.x < 0.0)
                continue;
            float candidateDistance = distance(candidate, position);
            if (candidateDistance < bestDistance) {
                bestDistance = candidateDistance;
                best         = candidate;
            }
        }
    if (u_Pass == PASS_JUMP)
        imageStore(u_Target, coordinate, vec4(best, 0.0, 0.0));
    else
        imageStore(u_Distance, coordinate, vec4(best.x < 0.0 ? 1000.0 : bestDistance / float(size.x) * u_TerrainWorldSize));
}
