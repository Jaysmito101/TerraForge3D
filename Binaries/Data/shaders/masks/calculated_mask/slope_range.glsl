float evaluate(inout MaskContext context)
{
    return RangeMask(SlopeDegrees(context.uv), 0.0, 90.0);
}
