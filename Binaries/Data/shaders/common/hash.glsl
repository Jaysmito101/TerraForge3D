#ifndef TF3D_HASH_GLSL
#define TF3D_HASH_GLSL

uint tf3d_hash(uint value)
{
    uint state = value * 747796405u + 2891336453u;
    uint word  = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

uint tf3d_hash(uvec2 value)
{
    return tf3d_hash(value.x ^ tf3d_hash(value.y));
}

uint tf3d_hash(uvec3 value)
{
    return tf3d_hash(value.x ^ tf3d_hash(value.yz));
}

uint tf3d_hash(uvec4 value)
{
    return tf3d_hash(value.x ^ tf3d_hash(value.yzw));
}

float tf3d_hash_to_unit(uint hash)
{
    return float(hash >> 8u) / 16777216.0;
}

vec3 tf3d_hash_cell(ivec3 cell, int seed)
{
    uint x = tf3d_hash(uvec4(cell, seed));
    uint y = tf3d_hash(x);
    uint z = tf3d_hash(y);
    return vec3(uvec3(x, y, z) >> 8u) / 16777216.0;
}

float tf3d_hash12(vec2 p, float seed)
{
    precise vec3 value = fract(vec3(p.xyx + seed) * 0.1031);
    value += dot(value, value.yzx + 33.33);
    precise float result = fract((value.x + value.y) * value.z);
    return result;
}

vec2 tf3d_hash22(vec2 p, float seed)
{
    return vec2(
        tf3d_hash12(p + vec2(17.0, 3.0), seed),
        tf3d_hash12(p + vec2(5.0, 29.0), seed + 19.19));
}

float tf3d_interleaved_gradient_noise(ivec2 pixel)
{
    return fract(52.9829189 * fract(dot(vec2(pixel), vec2(0.06711056, 0.00583715))));
}

#endif
