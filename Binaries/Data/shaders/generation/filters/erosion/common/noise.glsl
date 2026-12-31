#define u_NoiseFrequency 1.0f
#define u_NoiseAlgorithm TF3D_NOISE_SIMPLEX
#define u_NoiseSeed      0
#define u_NoiseWarp      0.0f
#define u_NoiseJitter    0.85f
#include "common/noise_2d.glsl"

uniform int u_Seed;

float noiseSeed()
{
    return float(abs(u_Seed) % 9973);
}
