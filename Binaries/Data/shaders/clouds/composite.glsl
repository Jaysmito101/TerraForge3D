#version 430 core

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(binding = 0, rgba16f) uniform image2D u_Scene;

uniform sampler2D u_Clouds;
uniform sampler2D u_CloudDistance;
uniform sampler2D u_SceneDepth;
uniform mat4 u_InverseProjectionView;

#include "common/math.glsl"

void main()
{
    ivec2 coordinate = ivec2(gl_GlobalInvocationID.xy);
    ivec2 size       = imageSize(u_Scene);
    if (any(greaterThanEqual(coordinate, size)))
        return;

    vec2 uv             = (vec2(coordinate) + 0.5) / vec2(size);
    float depth         = texelFetch(u_SceneDepth, coordinate, 0).r;
    float sceneDistance = depth >= 1.0 ? 1e6 : length(tf3d_unproject(u_InverseProjectionView, uv, depth) - tf3d_unproject(u_InverseProjectionView, uv, 0.0));

    ivec2 cloudSize    = textureSize(u_Clouds, 0);
    vec2 cloudPosition = uv * vec2(cloudSize) - 0.5;
    ivec2 center       = ivec2(round(cloudPosition));
    vec4 sum           = vec4(0.0);
    float weightSum    = 0.0;
    for (int y = -2; y <= 2; ++y)
        for (int x = -2; x <= 2; ++x) {
            ivec2 tap         = clamp(center + ivec2(x, y), ivec2(0), cloudSize - 1);
            vec2 offset       = vec2(center + ivec2(x, y)) - cloudPosition;
            float tapDistance = texelFetch(u_CloudDistance, tap, 0).r;
            float difference  = abs(tapDistance - sceneDistance) / max(min(tapDistance, sceneDistance), 1e-4);
            float weight      = exp(-0.45 * dot(offset, offset)) * (exp(-difference * 40.0) + 1e-4);
            sum += texelFetch(u_Clouds, tap, 0) * weight;
            weightSum += weight;
        }
    sum /= weightSum;

    vec4 scene = imageLoad(u_Scene, coordinate);
    imageStore(u_Scene, coordinate, vec4(scene.rgb * sum.a + sum.rgb, scene.a));
}
