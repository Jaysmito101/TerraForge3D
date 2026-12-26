#version 430 core

#include "common/sampling.glsl"
#include "common/brdf.glsl"

layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

const uint NumSamples = 512;

layout(binding = 0, rg16f) restrict writeonly uniform image2D outputLut;

vec2 IntegrateBRDF(float nDotV, float roughness)
{
    float safeRoughness = max(roughness, 0.04);
    vec3 V              = vec3(sqrt(max(0.0, 1.0 - nDotV * nDotV)), 0.0, nDotV);
    float A             = 0.0;
    float B             = 0.0;

    for (uint i = 0; i < NumSamples; ++i) {
        vec2 Xi = tf3d_sampleHammersley(i, NumSamples);
        vec3 H  = tf3d_sample_ggx(Xi, safeRoughness);
        vec3 L  = normalize(2.0 * dot(V, H) * H - V);

        float nDotL = max(L.z, 0.0);
        float nDotH = max(H.z, 0.0);
        float vDotH = max(dot(V, H), 0.0);
        if (nDotL > 0.0) {
            float G    = tf3d_smith_geometry(nDotV, nDotL, safeRoughness);
            float GVis = (G * vDotH) / max(nDotH * nDotV, TF3D_EPSILON);
            float Fc   = pow(1.0 - vDotH, 5.0);
            A += (1.0 - Fc) * GVis;
            B += Fc * GVis;
        }
    }

    return vec2(A, B) / float(NumSamples);
}

void main()
{
    ivec2 size  = imageSize(outputLut);
    ivec2 pixel = ivec2(gl_GlobalInvocationID.xy);
    if (pixel.x >= size.x || pixel.y >= size.y)
        return;

    vec2 uv   = (vec2(pixel) + vec2(0.5)) / vec2(size);
    vec2 brdf = IntegrateBRDF(uv.x, uv.y);
    imageStore(outputLut, pixel, vec4(brdf, 0.0, 1.0));
}
