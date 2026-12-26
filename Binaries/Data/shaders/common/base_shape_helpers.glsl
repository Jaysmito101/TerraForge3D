#include "common/hash.glsl"
#include "common/math.glsl"

const float TF3D_SHAPE_EPSILON = 0.00001;

float tf3d_shape_positive(float value, float minimumValue)
{
    return max(abs(value), minimumValue);
}

vec2 tf3d_shape_rotate(vec2 value, float degrees)
{
    return tf3d_rotation(-radians(clamp(degrees, -36000.0, 36000.0))) * value;
}

float tf3d_shape_seed_offset(int seed)
{
    const int LIMIT = 512;
    if (abs(seed) <= LIMIT) {
        return float(seed);
    }
    return float(tf3d_hash(uint(seed)) % 65536u) / 128.0 + 0.37;
}

float tf3d_shape_smoothstep(float edge0, float edge1, float value)
{
    float edgeDistance = abs(edge1 - edge0);
    if (edgeDistance < TF3D_SHAPE_EPSILON)
        return step(edge0, value);

    float low        = min(edge0, edge1);
    float high       = max(edge0, edge1);
    float transition = smoothstep(low, high, value);
    return edge0 < edge1 ? transition : 1.0 - transition;
}

float tf3d_shape_smootherstep(float edge0, float edge1, float value)
{
    float t = clamp((value - edge0) / max(edge1 - edge0, TF3D_SHAPE_EPSILON), 0.0, 1.0);
    return tf3d_fade(t);
}

float tf3d_shape_smin_cubic(float a, float b, float blend)
{
    float k = max(abs(blend), TF3D_SHAPE_EPSILON);
    float h = max(k - abs(a - b), 0.0) / k;
    return min(a, b) - h * h * h * k / 6.0;
}

float tf3d_shape_smin(float a, float b, float blend)
{
    float k = max(abs(blend), TF3D_SHAPE_EPSILON);
    float h = clamp(0.5 + 0.5 * (b - a) / k, 0.0, 1.0);
    return mix(b, a, h) - k * h * (1.0 - h);
}

float tf3d_shape_smax(float a, float b, float blend)
{
    float k = max(abs(blend), TF3D_SHAPE_EPSILON);
    float h = clamp(0.5 + 0.5 * (a - b) / k, 0.0, 1.0);
    return mix(b, a, h) + k * h * (1.0 - h);
}
