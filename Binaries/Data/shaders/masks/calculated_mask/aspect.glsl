float evaluate(inout MaskContext context)
{
    vec2 downhill = -TerrainGradient(context.uv);
    float aspect  = mod(degrees(atan(downhill.y, downhill.x)) + 360.0, 360.0);
    // Flat ground faces no direction.
    return DirectionMask(aspect) * smoothstep(0.01, 0.05, length(downhill));
}
