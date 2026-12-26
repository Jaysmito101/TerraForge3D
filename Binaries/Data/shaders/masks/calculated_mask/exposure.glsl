float evaluate(inout MaskContext context)
{
    vec2 downhill  = -TerrainGradient(context.uv);
    vec2 direction = vec2(cos(radians(u_Direction)), sin(radians(u_Direction)));
    // Nearly flat ground settles at 0.5 instead of picking up a random direction.
    float facing = dot(downhill, direction) / sqrt(dot(downhill, downhill) + 0.001);
    return RangeMask(0.5 + 0.5 * facing, 0.0, 1.0);
}
