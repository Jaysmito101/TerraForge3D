#version 430 core

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(binding = 0, rgba16f) uniform image2D u_Output;

uniform sampler2D u_Source;
uniform int u_SourceLevel;
uniform float u_Spread;

void main()
{
    ivec2 coordinate = ivec2(gl_GlobalInvocationID.xy);
    ivec2 size       = imageSize(u_Output);
    if (any(greaterThanEqual(coordinate, size)))
        return;

    vec2 uv      = (vec2(coordinate) + 0.5) / vec2(size);
    vec2 texel   = 1.0 / vec2(textureSize(u_Source, u_SourceLevel));
    vec3 blurred = vec3(0.0);
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            blurred += textureLod(u_Source, uv + vec2(x, y) * texel, float(u_SourceLevel)).rgb *
                       float((2 - abs(x)) * (2 - abs(y))) / 16.0;
        }
    }

    vec3 sharp = imageLoad(u_Output, coordinate).rgb;
    imageStore(u_Output, coordinate, vec4(mix(sharp, blurred, u_Spread), 1.0));
}
