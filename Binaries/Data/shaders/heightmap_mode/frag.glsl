#version 430 core

out vec4 FragColor;

in VertexData
{
    vec3 position;
    vec3 normal;
    vec2 texCoord;
}
fragmentInput;

layout(TF3D_FIELD_FORMAT, binding = 0) readonly uniform image2D u_Heightmap;

uniform int u_Resolution;
uniform int u_SubTileSize;
uniform float u_TileSize;
uniform float u_HeightmapMin;
uniform float u_HeightmapMax;

void main()
{
    ivec2 coordinate = clamp(ivec2(fragmentInput.texCoord * u_Resolution), ivec2(0), ivec2(u_Resolution - 1));
    float height     = imageLoad(u_Heightmap, coordinate).r;
    FragColor        = vec4(vec3((height - u_HeightmapMin) / (u_HeightmapMax - u_HeightmapMin)), 1.0);
}
