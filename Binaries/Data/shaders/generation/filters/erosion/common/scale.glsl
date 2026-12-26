const float TERRAIN_WIDTH = 9.5f;

uniform int u_Resolution;

float cellSize()
{
    return TERRAIN_WIDTH / float(u_Resolution);
}

bool inGrid(ivec2 p)
{
    return all(greaterThanEqual(p, ivec2(0))) && all(lessThan(p, ivec2(u_Resolution)));
}

ivec2 bounded(ivec2 p)
{
    return clamp(p, ivec2(0), ivec2(u_Resolution - 1));
}

// texels in a fraction of the terrain
int strideFor(int divisor)
{
    return max(u_Resolution / divisor, 1);
}
