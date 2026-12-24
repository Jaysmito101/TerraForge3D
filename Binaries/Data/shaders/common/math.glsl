#ifndef TF3D_MATH_GLSL
#define TF3D_MATH_GLSL

const float TF3D_PI = 3.141592653589793;
const float TF3D_TWO_PI = 6.283185307179586;
const float TF3D_HALF_PI = 1.5707963267948966;
const float TF3D_INV_PI = 0.3183098861837907;
const float TF3D_GOLDEN_ANGLE = 2.399963;
const float TF3D_EPSILON = 0.00001;

mat2 tf3d_rotation(float angle)
{
	float cosine = cos(angle);
	float sine = sin(angle);
	return mat2(cosine, sine, -sine, cosine);
}

float tf3d_fade(float t)
{
	return t * t * t * (t * (t * 6.0 - 15.0) + 10.0);
}

vec2 tf3d_fade(vec2 t)
{
	return t * t * t * (t * (t * 6.0 - 15.0) + 10.0);
}

vec3 tf3d_fade(vec3 t)
{
	return t * t * t * (t * (t * 6.0 - 15.0) + 10.0);
}

float tf3d_luminance(vec3 color)
{
	return dot(color, vec3(0.2126, 0.7152, 0.0722));
}

vec3 tf3d_unproject(mat4 inverseProjectionView, vec2 screenUv, float depth)
{
	vec4 world = inverseProjectionView * vec4(vec3(screenUv, depth) * 2.0 - 1.0, 1.0);
	return world.xyz / world.w;
}

uint tf3d_float_to_ordered_uint(float value)
{
	uint bits = floatBitsToUint(value);
	return (bits & 0x80000000u) != 0u ? ~bits : bits ^ 0x80000000u;
}

float tf3d_ordered_uint_to_float(uint value)
{
	return uintBitsToFloat((value & 0x80000000u) != 0u ? value ^ 0x80000000u : ~value);
}

#endif
