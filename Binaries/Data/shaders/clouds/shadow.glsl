#version 430 core

layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

layout(binding = 0, r16f) writeonly uniform image2D u_Output;

uniform vec3 u_ToSun;
uniform float u_HalfSize;

#include "common/cloud_volume.glsl"

const int STEPS = 24;

void main()
{
	ivec2 size = imageSize(u_Output);
	ivec2 coordinate = ivec2(gl_GlobalInvocationID.xy);
	if (any(greaterThanEqual(coordinate, size))) return;

	vec2 plane = ((vec2(coordinate) + 0.5) / vec2(size) * 2.0 - 1.0) * u_HalfSize;
	vec3 origin = vec3(plane.x, u_CloudBottom, plane.y);
	float rayLength = (u_CloudTop - u_CloudBottom) / u_ToSun.y;
	float opticalDepth = 0.0;
	for (int index = 0; index < STEPS; ++index)
		opticalDepth += TF3D_CloudDensity(origin + u_ToSun * rayLength * (float(index) + 0.5) / float(STEPS), false);
	opticalDepth *= rayLength / float(STEPS);
	imageStore(u_Output, coordinate, vec4(exp(-opticalDepth * 0.35)));
}
