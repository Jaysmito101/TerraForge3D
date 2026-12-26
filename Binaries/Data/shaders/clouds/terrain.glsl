#version 430 core

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(binding = 0, rg32f) writeonly uniform image2D u_Output;

uniform sampler2D u_HeightPyramid;
uniform bool u_HasTerrain;
uniform float u_TerrainHeightOffset;
uniform float u_TerrainWorldSize;
uniform vec3 u_ToSun;

const int STEPS        = 256;
const float NO_TERRAIN = -1e6;

float TerrainHeight(vec2 uv)
{
    if (!u_HasTerrain || any(notEqual(uv, clamp(uv, 0.0, 1.0))))
        return NO_TERRAIN;
    return textureLod(u_HeightPyramid, uv, 0.0).g + u_TerrainHeightOffset;
}

void main()
{
    ivec2 coordinate   = ivec2(gl_GlobalInvocationID.xy);
    vec2 uv            = (vec2(coordinate) + 0.5) / vec2(imageSize(u_Output));
    float groundHeight = TerrainHeight(uv);
    float shadowHeight = groundHeight;

    float horizontal = max(length(u_ToSun.xz), 1e-4);
    vec2 uvStep      = u_ToSun.xz / horizontal * sqrt(2.0) / float(STEPS);
    float rise       = u_ToSun.y / horizontal * sqrt(2.0) / float(STEPS) * u_TerrainWorldSize;
    for (int index = 1; index <= STEPS; ++index) {
        vec2 sampleUv = uv + uvStep * float(index);
        if (any(notEqual(sampleUv, clamp(sampleUv, 0.0, 1.0))))
            break;
        shadowHeight = max(shadowHeight, TerrainHeight(sampleUv) - rise * float(index));
    }
    imageStore(u_Output, coordinate, vec4(groundHeight, shadowHeight, 0.0, 0.0));
}
