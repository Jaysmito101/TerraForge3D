#ifndef TF3D_CUBEMAP_GLSL
#define TF3D_CUBEMAP_GLSL

vec3 tf3d_cube_direction(ivec3 texel, vec2 size)
{
    vec2 st = (vec2(texel.xy) + 0.5) / size;
    vec2 uv = 2.0 * vec2(st.x, 1.0 - st.y) - 1.0;
    if (texel.z == 0)
        return normalize(vec3(1.0, uv.y, -uv.x));
    if (texel.z == 1)
        return normalize(vec3(-1.0, uv.y, uv.x));
    if (texel.z == 2)
        return normalize(vec3(uv.x, 1.0, -uv.y));
    if (texel.z == 3)
        return normalize(vec3(uv.x, -1.0, uv.y));
    if (texel.z == 4)
        return normalize(vec3(uv.x, uv.y, 1.0));
    return normalize(vec3(-uv.x, uv.y, -1.0));
}

#endif
