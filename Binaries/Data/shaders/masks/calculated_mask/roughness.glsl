float evaluate(inout MaskContext context)
{
    return RangeMask(RoughnessValue(context.uv), 0.0, 1.0);
}
