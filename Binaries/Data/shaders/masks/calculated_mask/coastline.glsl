float evaluate(inout MaskContext context)
{
    return RangeMask(TerrainValue(context.coordinate) - u_SeaLevel, -kUnlimited, kUnlimited,
                     TerrainValueChange(context.coordinate));
}
