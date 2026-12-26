float evaluate(inout MaskContext context)
{
    float curvature = CurvatureValue(context.uv);
    return ThresholdMask(CurvatureResponse(u_Feature != 0 ? -curvature : curvature));
}
