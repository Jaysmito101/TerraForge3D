#version 430 core

layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

layout(binding = 0, rgba16f) writeonly uniform image2D u_Output;

uniform float u_Time;

const int WAVE_COUNT          = 40;
const float LOWEST_FREQUENCY  = 4.0;
const float HIGHEST_FREQUENCY = 48.0;

#include "common/hash.glsl"
#include "common/math.glsl"

float WaveRandom(int wave, int channel)
{
    return tf3d_hash_to_unit(tf3d_hash(uvec2(wave, channel)));
}

void main()
{
    ivec2 size       = imageSize(u_Output);
    ivec2 coordinate = ivec2(gl_GlobalInvocationID.xy);
    if (any(greaterThanEqual(coordinate, size)))
        return;
    vec2 position = (vec2(coordinate) + 0.5) / vec2(size);

    float height     = 0.0;
    vec2 slope       = vec2(0.0);
    float meanSquare = 0.0;
    for (int index = 0; index < WAVE_COUNT; ++index) {
        float progress  = float(index) / float(WAVE_COUNT - 1);
        float frequency = LOWEST_FREQUENCY * pow(HIGHEST_FREQUENCY / LOWEST_FREQUENCY, progress);
        float spread    = mix(0.5, 1.5, progress);
        float angle     = (WaveRandom(index, 0) + WaveRandom(index, 1) - 1.0) * spread;
        vec2 wave       = round(frequency * vec2(cos(angle), sin(angle)));
        float cycles    = max(length(wave), 1.0);
        float steepness = pow(cycles / LOWEST_FREQUENCY, -0.28);

        float phase = TF3D_TWO_PI * (dot(wave, position) + WaveRandom(index, 2)) - u_Time * sqrt(cycles) * 2.0;
        float crest = exp(sin(phase) - 1.0);
        height += steepness / (TF3D_TWO_PI * cycles) * (crest - 0.46576);
        slope += steepness * (wave / cycles) * cos(phase) * crest;
        meanSquare += steepness * steepness * 0.10763;
    }
    float scale = inversesqrt(meanSquare);
    height *= scale;
    slope *= scale;
    imageStore(u_Output, coordinate, vec4(height, slope, dot(slope, slope)));
}
