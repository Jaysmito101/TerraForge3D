float evaluate(inout MaskContext context)
{
    return RangeMask(TerrainValue(context.coordinate), -kUnlimited, kUnlimited,
                     TerrainValueChange(context.coordinate));
}
