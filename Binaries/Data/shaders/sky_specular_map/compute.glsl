#version 430 core

#include "common/sampling.glsl"
#include "common/color.glsl"
#include "common/brdf.glsl"
#include "common/cubemap.glsl"

layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

uniform int u_SampleCount;
const float MaxIblSampleLuminance = 32.0;

layout(binding = 0) uniform samplerCube inputTexture;
layout(binding = 1, rgba32f) restrict writeonly uniform imageCube outputTexture;

layout(location = 0) uniform float roughness;

void main(void)
{
    // Make sure we won't write past output when computing higher mipmap levels.
    ivec2 outputSize = imageSize(outputTexture);
    if (gl_GlobalInvocationID.x >= outputSize.x || gl_GlobalInvocationID.y >= outputSize.y) {
        return;
    }

    // Solid angle associated with a single cubemap texel at zero mipmap level.
    // This will come in handy for importance sampling below.
    vec2 inputSize = vec2(textureSize(inputTexture, 0));
    float wt       = 4.0 * TF3D_PI / (6 * inputSize.x * inputSize.y);

    // Approximation: Assume zero viewing angle (isotropic reflections).
    vec3 N  = tf3d_cube_direction(ivec3(gl_GlobalInvocationID), vec2(outputSize));
    vec3 Lo = N;

    mat3 frame = tf3d_tangentFrame(N);

    vec3 color            = vec3(0);
    float weight          = 0.0;
    float filterRoughness = max(roughness, 0.04);

    uint NumSamples = uint(u_SampleCount);
    // Convolve environment map using GGX NDF importance sampling.
    // Weight by cosine term since Epic claims it generally improves quality.
    for (uint i = 0; i < NumSamples; ++i) {
        vec2 u  = tf3d_sampleHammersley(i, NumSamples);
        vec3 Lh = frame * tf3d_sample_ggx(u, filterRoughness);

        // Compute incident direction (Li) by reflecting viewing direction (Lo) around half-vector (Lh).
        vec3 Li = 2.0 * dot(Lo, Lh) * Lh - Lo;

        float cosLi = dot(N, Li);
        if (cosLi > 0.0) {
            // Use Mipmap Filtered Importance Sampling to improve convergence.
            // See: https://developer.nvidia.com/gpugems/GPUGems3/gpugems3_ch20.html, section 20.4

            float cosLh = max(dot(N, Lh), 0.0);

            // GGX normal distribution function (D term) probability density function.
            // Scaling by 1/4 is due to change of density in terms of Lh to Li (and since N=V, rest of the scaling factor cancels out).
            float pdf = max(tf3d_ggx_distribution(cosLh, filterRoughness) * 0.25, TF3D_EPSILON);

            // Solid angle associated with this sample.
            float ws = 1.0 / (NumSamples * pdf);

            // Mip level to sample from.
            float maxInputLod = max(float(textureQueryLevels(inputTexture) - 1), 0.0);
            float mipLevel    = clamp(0.5 * log2(ws / wt) + 1.0, 0.0, maxInputLod);

            vec3 sampleRadiance = textureLod(inputTexture, Li, mipLevel).rgb;
            color += tf3d_limit_luminance(sampleRadiance, MaxIblSampleLuminance) * cosLi;
            weight += cosLi;
        }
    }
    color /= max(weight, TF3D_EPSILON);

    imageStore(outputTexture, ivec3(gl_GlobalInvocationID), vec4(color, 1.0));
}
