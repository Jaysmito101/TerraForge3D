#ifndef TF3D_BRDF_GLSL
#define TF3D_BRDF_GLSL

#include "common/math.glsl"

float tf3d_ggx_distribution(float nDotH, float roughness)
{
    float alpha        = roughness * roughness;
    float alphaSquared = alpha * alpha;
    float denominator  = nDotH * nDotH * (alphaSquared - 1.0) + 1.0;
    return alphaSquared / (TF3D_PI * denominator * denominator);
}

float tf3d_schlick_ggx_geometry(float nDotV, float roughness)
{
    float k = ((roughness + 1.0) * (roughness + 1.0)) * 0.125;
    return nDotV / max(nDotV * (1.0 - k) + k, TF3D_EPSILON);
}

float tf3d_smith_geometry(float nDotV, float nDotL, float roughness)
{
    return tf3d_schlick_ggx_geometry(nDotV, roughness) * tf3d_schlick_ggx_geometry(nDotL, roughness);
}

vec3 tf3d_sample_ggx(vec2 samplePoint, float roughness)
{
    float alpha    = roughness * roughness;
    float phi      = TF3D_TWO_PI * samplePoint.x;
    float cosTheta = sqrt((1.0 - samplePoint.y) / (1.0 + (alpha * alpha - 1.0) * samplePoint.y));
    float sinTheta = sqrt(max(0.0, 1.0 - cosTheta * cosTheta));
    return vec3(cos(phi) * sinTheta, sin(phi) * sinTheta, cosTheta);
}

#endif
