float evaluate(inout MaskContext context)
{
    return RangeMask(CurvatureResponse(abs(CurvatureValue(context.uv))), 0.0, 1.0);
}
