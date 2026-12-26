float evaluate(inout MaskContext context)
{
    vec2 borderDistance = min(context.uv, vec2(1.0) - context.uv);
    return RangeMask(2.0 * min(borderDistance.x, borderDistance.y), 0.0, 1.0, 2.0 / float(u_Resolution));
}
