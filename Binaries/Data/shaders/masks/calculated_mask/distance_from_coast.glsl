float evaluate(inout MaskContext context)
{
    return RangeMask(abs(TerrainValue(context.coordinate) - u_SeaLevel), 0.0, kUnlimited,
                     TerrainValueChange(context.coordinate));
}
