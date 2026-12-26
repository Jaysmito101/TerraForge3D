float evaluate(inout MaskContext context)
{
    return RangeMask(AmbientCavity(context.uv), 0.0, 1.0);
}
