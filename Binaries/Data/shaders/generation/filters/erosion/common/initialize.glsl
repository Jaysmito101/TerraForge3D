#version 430 core

layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

#include "../../common/field_statistics.glsl"
#include "scale.glsl"

layout(binding = 0) uniform sampler2D u_Input;
layout(rg32f, binding = 0) writeonly uniform image2D u_Bed;

uniform int u_TerrainResolution;
uniform float u_Relief;

void main()
{
    ivec2 p = ivec2(gl_GlobalInvocationID.xy);
    if (!inGrid(p)) {
        return;
    }

    // average the terrain under this cell
    ivec2 first = p * u_TerrainResolution / u_Resolution;
    ivec2 last  = max((p + 1) * u_TerrainResolution / u_Resolution, first + 1);
    float sum   = 0.0f;
    for (int y = first.y; y < last.y; ++y) {
        for (int x = first.x; x < last.x; ++x) {
            sum += texelFetch(u_Input, ivec2(x, y), 0).r;
        }
    }
    ivec2 size   = last - first;
    float height = sum / float(size.x * size.y);
    
    // height in metres above the lowest point
    float bed = (height - tf3dFieldMinimum()) / max(tf3dFieldFullRange(), 0.00001f) * u_Relief;
    imageStore(u_Bed, p, vec4(bed, bed, 0.0f, 0.0f));
}
