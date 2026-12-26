#version 430 core

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

// Signed relief: positive on ridges, negative in creases, zero on smooth slopes.
layout(binding = 0, r16f) writeonly uniform image2D u_Output;

uniform sampler2D u_HeightPyramid;
uniform int u_PyramidLevels;
uniform int u_OutputResolution;
uniform float u_TerrainWorldSize;
uniform float u_CavityScale;

#include "common/math.glsl"
#include "common/heightfield_pyramid_sampling.glsl"

const int SCALE_COUNT  = 3;
const int RING_SAMPLES = 8;

float RingCurvature(vec2 uv, float radiusUv, float rotation)
{
    float baseTexels = radiusUv * float(textureSize(u_HeightPyramid, 0).x - 1);
    int level        = clamp(int(floor(log2(max(baseTexels * 0.5, 1.0)))), 0, u_PyramidLevels - 1);
    float center     = TF3D_SamplePyramidChannel(u_HeightPyramid, uv, level, 2);

    float difference = 0.0;
    float pairs      = 0.0;
    for (int index = 0; index < RING_SAMPLES / 2; ++index) {
        float angle = rotation + TF3D_PI * float(index) / float(RING_SAMPLES / 2);
        vec2 offset = vec2(cos(angle), sin(angle)) * radiusUv;
        vec4 ends   = vec4(uv + offset, uv - offset);
        if (any(lessThan(ends, vec4(0.0))) || any(greaterThan(ends, vec4(1.0))))
            continue;
        difference += center - 0.5 * (TF3D_SamplePyramidChannel(u_HeightPyramid, ends.xy, level, 2) +
                                      TF3D_SamplePyramidChannel(u_HeightPyramid, ends.zw, level, 2));
        pairs += 1.0;
    }
    return pairs > 0.0 ? difference / (pairs * radiusUv * u_TerrainWorldSize) : 0.0;
}

void main()
{
    ivec2 outputCoordinate = ivec2(gl_GlobalInvocationID.xy);
    if (outputCoordinate.x >= u_OutputResolution || outputCoordinate.y >= u_OutputResolution)
        return;

    vec2 uv                          = (vec2(outputCoordinate) + vec2(0.5)) / float(u_OutputResolution);
    const float radii[SCALE_COUNT]   = float[](0.0020, 0.0055, 0.0150);
    const float weights[SCALE_COUNT] = float[](0.40, 0.35, 0.25);

    vec3 normal      = TF3D_SamplePyramidTerrainNormal(u_HeightPyramid, uv, vec2(u_TerrainWorldSize));
    float slopeScale = normal.y * mix(1.0, normal.y, 0.5);

    float relief = 0.0;
    for (int scale = 0; scale < SCALE_COUNT; ++scale) {
        float radiusUv  = max(radii[scale] * u_CavityScale,
                              1.5 / float(max(textureSize(u_HeightPyramid, 0).x - 1, 1)));
        float curvature = RingCurvature(uv, radiusUv, float(scale) * 0.4) * slopeScale * 9.0;
        relief += weights[scale] * curvature / (1.0 + abs(curvature));
    }
    imageStore(u_Output, outputCoordinate, vec4(relief));
}
