#version 430 core

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(binding = 0, r8) writeonly uniform image2D u_Output;

uniform sampler2D u_HeightPyramid;
uniform int u_PyramidLevels;
uniform float u_SeaLevel;
uniform float u_TerrainWorldSize;
uniform vec3 u_ToSun;
uniform float u_SunAngularRadius;

#include "common/heightfield_ray_query.glsl"
#include "common/sun_disc.glsl"

const int SAMPLES = 12;

void main()
{
    ivec2 size       = imageSize(u_Output);
    ivec2 coordinate = ivec2(gl_GlobalInvocationID.xy);
    if (any(greaterThanEqual(coordinate, size)))
        return;

    vec2 uv       = (vec2(coordinate) + 0.5) / vec2(size);
    float visible = 0.0;
    for (int index = 0; index < SAMPLES; ++index) {
        vec3 direction = TF3D_SunDiscDirection(u_ToSun, u_SunAngularRadius,
                                               sqrt((float(index) + 0.5) / float(SAMPLES)), float(index) * TF3D_GOLDEN_ANGLE);
        bool occluded  = HeightfieldRayOccluded(u_HeightPyramid, uv, u_SeaLevel + 0.0005, direction,
                                                vec2(u_TerrainWorldSize), 0.0005, u_PyramidLevels);
        visible += occluded ? 0.0 : 1.0;
    }
    imageStore(u_Output, coordinate, vec4(visible / float(SAMPLES)));
}
