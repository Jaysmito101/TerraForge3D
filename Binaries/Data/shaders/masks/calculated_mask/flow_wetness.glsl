float evaluate(inout MaskContext context)
{
    return RangeMask(LocalWetness(context.uv), 0.0, 1.0);
}
