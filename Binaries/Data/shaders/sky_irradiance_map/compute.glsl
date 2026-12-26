#version 430 core

#include "common/sampling.glsl"
#include "common/color.glsl"
#include "common/cubemap.glsl"

uniform int u_SampleCount;
uniform float u_SourceLod;
const float MaxIblSampleLuminance = 32.0;

uniform samplerCube u_InputTexture;

layout(binding = 0, rgba32f) uniform imageCube outputTexture;

layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

void main(void)
{
    ivec2 outputSize = imageSize(outputTexture);
    if (gl_GlobalInvocationID.x >= uint(outputSize.x) ||
        gl_GlobalInvocationID.y >= uint(outputSize.y)) {
        return;
    }

    vec3 N     = tf3d_cube_direction(ivec3(gl_GlobalInvocationID), vec2(outputSize));
    mat3 frame = tf3d_tangentFrame(N);

    // Monte Carlo integration of incoming hemispherical irradiance.
    uint NumSamples = uint(u_SampleCount);
    vec3 irradiance = vec3(0);
    for (uint i = 0; i < NumSamples; ++i) {
        vec2 u  = tf3d_sampleHammersley(i, NumSamples);
        vec3 Li = frame * tf3d_sampleCosineHemisphere(u.x, u.y);

        // With cosine-weighted sampling, cos(theta) / PDF = TF3D_PI.
        vec3 sampleRadiance = textureLod(u_InputTexture, Li, u_SourceLod).rgb;
        irradiance += TF3D_PI * tf3d_limit_luminance(sampleRadiance, MaxIblSampleLuminance);
    }
    irradiance /= vec3(NumSamples);

    imageStore(outputTexture, ivec3(gl_GlobalInvocationID), vec4(irradiance, 1.0));
}
