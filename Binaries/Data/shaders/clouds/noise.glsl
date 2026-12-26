#version 430 core

layout(local_size_x = 8, local_size_y = 8, local_size_z = 8) in;

layout(binding = 0, rg8) writeonly uniform image3D u_Output;

#include "common/hash.glsl"
#include "common/math.glsl"

const int SEED = 38480;

vec3 TilingRandom(ivec3 cell, int period)
{
    return tf3d_hash_cell((cell % period + period) % period, SEED + period);
}

float Worley(vec3 position, int period)
{
    position *= float(period);
    ivec3 cell    = ivec3(floor(position));
    vec3 local    = fract(position);
    float nearest = 1.0;
    for (int z = -1; z <= 1; ++z)
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x) {
                ivec3 offset = ivec3(x, y, z);
                vec3 delta   = vec3(offset) + TilingRandom(cell + offset, period) - local;
                nearest      = min(nearest, dot(delta, delta));
            }
    return 1.0 - sqrt(nearest);
}

float GradientNoise(vec3 position, int period)
{
    position *= float(period);
    ivec3 cell = ivec3(floor(position));
    vec3 local = fract(position);
    vec3 blend = tf3d_fade(local);
    float corners[8];
    for (int index = 0; index < 8; ++index) {
        ivec3 offset   = ivec3(index & 1, (index >> 1) & 1, index >> 2);
        corners[index] = dot(normalize(TilingRandom(cell + offset, period) * 2.0 - 1.0), local - vec3(offset));
    }
    vec4 alongX = mix(vec4(corners[0], corners[2], corners[4], corners[6]),
                      vec4(corners[1], corners[3], corners[5], corners[7]), blend.x);
    vec2 alongY = mix(alongX.xz, alongX.yw, blend.y);
    return mix(alongY.x, alongY.y, blend.z);
}

void main()
{
    ivec3 size       = imageSize(u_Output);
    ivec3 coordinate = ivec3(gl_GlobalInvocationID);
    if (any(greaterThanEqual(coordinate, size)))
        return;
    vec3 position = (vec3(coordinate) + 0.5) / vec3(size);

    float gradient = GradientNoise(position, 4) + 0.5 * GradientNoise(position, 8) + 0.25 * GradientNoise(position, 16);
    gradient       = clamp(gradient * 0.85 + 0.5, 0.0, 1.0);
    float billow   = 0.625 * Worley(position, 4) + 0.25 * Worley(position, 8) + 0.125 * Worley(position, 16);
    float shape    = clamp((gradient - (billow - 1.0)) / (2.0 - billow), 0.0, 1.0) * billow;
    float detail   = 0.55 * Worley(position, 8) + 0.3 * Worley(position, 16) + 0.15 * Worley(position, 28);
    imageStore(u_Output, coordinate, vec4(clamp(shape * 1.6, 0.0, 1.0), clamp(detail, 0.0, 1.0), 0.0, 0.0));
}
