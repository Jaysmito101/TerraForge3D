#version 430 core

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(binding = 0, r16) uniform image2D u_Output;

uniform sampler2D u_Heightmap;
uniform sampler2D u_HeightPyramid;
uniform int u_PyramidLevels;
uniform int u_OutputResolution;
uniform vec3 u_LightDirection;
uniform vec2 u_TerrainWorldSize;
uniform float u_HeightBias;
uniform float u_SunAngularRadius;
uniform int u_SampleStart;
uniform int u_SampleCount;

#include "common/heightfield_ray_query.glsl"
#include "common/sun_disc.glsl"

void main()
{
    ivec2 outputCoordinate = ivec2(gl_GlobalInvocationID.xy);
    if (outputCoordinate.x >= u_OutputResolution || outputCoordinate.y >= u_OutputResolution)
        return;

    vec2 uv                = (vec2(outputCoordinate) + vec2(0.5)) / float(u_OutputResolution);
    ivec2 heightmapSize    = textureSize(u_Heightmap, 0);
    ivec2 heightCoordinate = clamp(ivec2(uv * vec2(heightmapSize)), ivec2(0), heightmapSize - 1);
    float height           = texelFetch(u_Heightmap, heightCoordinate, 0).r;
    float visibleSamples   = 0.0;
    for (int index = 0; index < u_SampleCount; ++index) {
        bool occluded = HeightfieldRayOccluded(
            u_HeightPyramid,
            uv,
            height + u_HeightBias,
            TF3D_SampleSunDisc(u_LightDirection, u_SunAngularRadius, u_SampleStart + index, outputCoordinate),
            u_TerrainWorldSize,
            u_HeightBias,
            u_PyramidLevels);
        visibleSamples += occluded ? 0.0 : 1.0;
    }

    float accumulated = u_SampleStart > 0 ? imageLoad(u_Output, outputCoordinate).r * float(u_SampleStart) : 0.0;
    imageStore(u_Output, outputCoordinate,
               vec4((accumulated + visibleSamples) / float(u_SampleStart + u_SampleCount)));
}
