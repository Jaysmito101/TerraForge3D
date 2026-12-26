#version 430 core

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(binding = 0, rgba8) writeonly uniform image2D u_Output;

uniform sampler2D u_Scene;
uniform sampler2D u_Bloom;
uniform float u_BloomIntensity;
uniform float u_Vignette;
uniform float u_EdgeBlur;
uniform float u_Grain;
uniform bool u_DisplayReferred;

#include "common/hash.glsl"
#include "common/math.glsl"
#include "common/tonemapping.glsl"

vec3 SampleScene(vec2 uv, vec2 size, float edge, vec3 center)
{
    float radius = u_EdgeBlur * 0.014 * size.y * smoothstep(0.3, 1.7, edge);
    if (radius < 0.5)
        return center;
    const int TAPS  = 24;
    vec3 sum        = center;
    float weightSum = 1.0;
    for (int index = 0; index < TAPS; ++index) {
        float angle = float(index) * TF3D_GOLDEN_ANGLE;
        vec2 offset = vec2(cos(angle), sin(angle)) * sqrt((float(index) + 0.5) / float(TAPS)) * radius;
        sum += textureLod(u_Scene, uv + offset / size, 0.0).rgb;
        weightSum += 1.0;
    }
    return sum / weightSum;
}

void main()
{
    ivec2 coordinate = ivec2(gl_GlobalInvocationID.xy);
    ivec2 size       = imageSize(u_Output);
    if (any(greaterThanEqual(coordinate, size)))
        return;

    vec3 color = texelFetch(u_Scene, coordinate, 0).rgb;
    if (u_DisplayReferred) {
        imageStore(u_Output, coordinate, vec4(clamp(color, 0.0, 1.0), 1.0));
        return;
    }

    vec2 uv     = (vec2(coordinate) + 0.5) / vec2(size);
    vec2 corner = uv * 2.0 - 1.0;
    float edge  = dot(corner, corner);
    color       = SampleScene(uv, vec2(size), edge, color);
    if (u_BloomIntensity > 0.0)
        color = mix(color, textureLod(u_Bloom, uv, 0.0).rgb, u_BloomIntensity);
    color *= 1.0 - u_Vignette * smoothstep(0.15, 2.0, edge);
    color      = TF3D_SceneToDisplay(color);
    uint grain = tf3d_hash(uvec2(coordinate));
    color += (tf3d_hash_to_unit(grain) + tf3d_hash_to_unit(tf3d_hash(grain)) - 1.0) * u_Grain;

    float noise = tf3d_interleaved_gradient_noise(coordinate);
    imageStore(u_Output, coordinate, vec4(color + (noise - 0.5) / 255.0, 1.0));
}
