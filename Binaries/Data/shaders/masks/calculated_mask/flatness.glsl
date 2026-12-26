float evaluate(inout MaskContext context)
{
    return RangeMask(1.0 - clamp(SlopeDegrees(context.uv) / 90.0, 0.0, 1.0), 0.0, 1.0);
}
