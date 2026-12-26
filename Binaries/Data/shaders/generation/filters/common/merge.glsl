#version 430 core

layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

#include "field_common.glsl"

layout(binding = 1) uniform sampler2D OperationData;
layout(binding = 2) uniform sampler2D u_MaskTexture;

uniform float u_Strength;
uniform int u_MergeMode;
uniform bool u_UseMask;
uniform bool u_InvertMask;

void main()
{
    ivec2 coordinate = ivec2(gl_GlobalInvocationID.xy);
    if (coordinate.x >= u_Resolution || coordinate.y >= u_Resolution)
        return;

    float inputValue     = texelFetch(InputData, coordinate, 0).r;
    float operationValue = texelFetch(OperationData, coordinate, 0).r;
    float maskValue      = u_UseMask ? texelFetch(u_MaskTexture, coordinate, 0).r : 1.0f;
    if (u_UseMask && u_InvertMask)
        maskValue = 1.0f - maskValue;
    float influence = clamp(u_Strength * maskValue, 0.0f, 1.0f);
    float target    = operationValue;
    if (u_MergeMode == 1)
        target = inputValue + operationValue;
    else if (u_MergeMode == 2)
        target = inputValue - operationValue;
    else if (u_MergeMode == 3)
        target = inputValue * operationValue;
    writeOutput(coordinate, mix(inputValue, target, influence));
}
