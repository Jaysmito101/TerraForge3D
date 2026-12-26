#version 430 core

layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

#include "common/math.glsl"
#include "common/cubemap.glsl"

uniform sampler2D u_InputTexture;

layout(binding = 0, rgba32f) uniform imageCube outputTexture;

void main(void)
{
    vec3 v      = tf3d_cube_direction(ivec3(gl_GlobalInvocationID), vec2(imageSize(outputTexture)));
    float phi   = atan(v.z, v.x);
    float theta = acos(v.y);
    vec2 uv     = vec2(phi / TF3D_TWO_PI + 0.5, theta / TF3D_PI);
    vec4 color  = textureLod(u_InputTexture, uv, 0.0);
    imageStore(outputTexture, ivec3(gl_GlobalInvocationID), color);
}
