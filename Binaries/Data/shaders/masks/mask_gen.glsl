#version 430 core

layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

layout(binding = 0) uniform sampler2D TerrainData;

layout(binding = 1, TF3D_MASK_FORMAT) writeonly uniform image2D u_MaskTexture;

layout(std430, binding = 2) readonly buffer StrokeSettingsBuffer
{
    vec4 u_StrokeSettings[]; // strength, size, falloff, mode
};

layout(std430, binding = 3) readonly buffer StrokeRangesBuffer
{
    ivec4 u_StrokeRanges[]; // point start, point count, box start, box count
};

layout(std430, binding = 4) readonly buffer StrokePointsBuffer
{
    vec4 u_StrokePoints[]; // normalized terrain position in xy
};

// Per stroke: one box around all its points, then one per TF3D_STROKE_BOX_SEGMENTS segments.
layout(std430, binding = 5) readonly buffer StrokeBoxesBuffer
{
    vec4 u_StrokeBoxes[]; // minimum in xy, maximum in zw
};

uniform int u_Resolution;
uniform int u_Mode;
uniform float u_TileSize;
uniform bool u_AllowNegativeValues;
uniform int u_StrokeCount;

/* TF3D_CALCULATED_MASK_UNIFORMS */

// common/noise_2d.glsl uses the canonical Noise* inspector uniform names.
#include "common/noise_2d.glsl"

const float kMaskReferenceResolution = 1024.0;
const float kMaximumReferenceRadius  = 64.0;

float TerrainValue(ivec2 coordinate)
{
    coordinate = clamp(coordinate, ivec2(0), ivec2(u_Resolution - 1));
    return texelFetch(TerrainData, coordinate, 0).r;
}

// Height change across one texel, used to antialias masks that select by height.
float TerrainValueChange(ivec2 coordinate)
{
    return 0.5 * length(vec2(
                     TerrainValue(coordinate + ivec2(1, 0)) - TerrainValue(coordinate - ivec2(1, 0)),
                     TerrainValue(coordinate + ivec2(0, 1)) - TerrainValue(coordinate - ivec2(0, 1))));
}

const float kUnlimited = 1.0e30;

float RangeMask(float value, float lowest, float highest, float change)
{
    float minimum    = min(u_Range.x, u_Range.y);
    float maximum    = max(u_Range.x, u_Range.y);
    float rangeWidth = max(maximum - minimum, 0.000001);
    float feather    = max(clamp(u_EdgeFeather, 0.0, 0.5) * rangeWidth, max(change, 0.000001));
    float lower      = minimum <= lowest ? 1.0 : smoothstep(minimum - feather, minimum + feather, value);
    float upper      = maximum >= highest ? 1.0 : 1.0 - smoothstep(maximum - feather, maximum + feather, value);
    return clamp(lower * upper, 0.0, 1.0);
}

float RangeMask(float value, float lowest, float highest)
{
    return RangeMask(value, lowest, highest, 0.01 * abs(u_Range.y - u_Range.x));
}

float ThresholdMask(float value)
{
    float threshold = clamp(u_Threshold, 0.0, 1.0);
    float feather   = clamp(u_EdgeFeather, 0.01, 0.5);
    return threshold <= 0.0 ? 1.0 : smoothstep(threshold - feather, threshold + feather, value);
}

struct Surface {
    float height;
    vec2 gradient;
    float laplacian;
};

float SurfaceTexel(ivec2 texel, ivec2 size, int level)
{
    ivec2 inside = clamp(texel, ivec2(0), size - 1);
    float value  = texelFetch(TerrainData, inside, level).r;
    if (texel == inside)
        return value;
    return 2.0 * value - texelFetch(TerrainData, clamp(2 * inside - texel, ivec2(0), size - 1), level).r;
}

vec4 SurfaceRow(ivec2 texel, ivec2 size, int level, bool inside)
{
    return inside
               ? vec4(
                     texelFetch(TerrainData, texel, level).r,
                     texelFetch(TerrainData, texel + ivec2(1, 0), level).r,
                     texelFetch(TerrainData, texel + ivec2(2, 0), level).r,
                     texelFetch(TerrainData, texel + ivec2(3, 0), level).r)
               : vec4(
                     SurfaceTexel(texel, size, level),
                     SurfaceTexel(texel + ivec2(1, 0), size, level),
                     SurfaceTexel(texel + ivec2(2, 0), size, level),
                     SurfaceTexel(texel + ivec2(3, 0), size, level));
}

bool SplineInside(ivec2 base, ivec2 size)
{
    return all(greaterThanEqual(base, ivec2(2))) && all(lessThan(base + 3, size));
}

vec4 SplineWeights(float t)
{
    float s = 1.0 - t;
    return vec4(s * s * s, 3.0 * t * t * t - 6.0 * t * t + 4.0, 3.0 * s * s * s - 6.0 * s * s + 4.0, t * t * t) / 6.0;
}

vec4 SplineSlopes(float t)
{
    float s = 1.0 - t;
    return vec4(-s * s, 3.0 * t * t - 4.0 * t, 4.0 * s - 3.0 * s * s, t * t) * 0.5;
}

float SurfaceHeightAtLevel(vec2 uv, int level)
{
    ivec2 size    = textureSize(TerrainData, level);
    vec2 position = uv * vec2(size) - 0.5;
    ivec2 base    = ivec2(floor(position));
    vec2 fraction = position - vec2(base);
    vec4 weightX  = SplineWeights(fraction.x);
    vec4 weightY  = SplineWeights(fraction.y);
    bool inside   = SplineInside(base, size);
    float height  = 0.0;
    for (int y = 0; y < 4; ++y)
        height += dot(SurfaceRow(base + ivec2(-1, y - 1), size, level, inside), weightX) * weightY[y];
    return height;
}

Surface SurfaceAtLevel(vec2 uv, int level)
{
    ivec2 size    = textureSize(TerrainData, level);
    vec2 position = uv * vec2(size) - 0.5;
    ivec2 base    = ivec2(floor(position));
    vec2 fraction = position - vec2(base);
    vec4 weightX  = SplineWeights(fraction.x);
    vec4 weightY  = SplineWeights(fraction.y);
    vec4 slopeX   = SplineSlopes(fraction.x);
    vec4 slopeY   = SplineSlopes(fraction.y);
    vec4 bendX    = vec4(1.0 - fraction.x, 3.0 * fraction.x - 2.0, 1.0 - 3.0 * fraction.x, fraction.x);
    vec4 bendY    = vec4(1.0 - fraction.y, 3.0 * fraction.y - 2.0, 1.0 - 3.0 * fraction.y, fraction.y);

    bool inside     = SplineInside(base, size);
    Surface surface = Surface(0.0, vec2(0.0), 0.0);
    for (int y = 0; y < 4; ++y) {
        vec4 row     = SurfaceRow(base + ivec2(-1, y - 1), size, level, inside);
        float height = dot(row, weightX);
        surface.height += height * weightY[y];
        surface.gradient += vec2(dot(row, slopeX) * weightY[y], height * slopeY[y]);
        surface.laplacian += dot(row, bendX) * weightY[y] + height * bendY[y];
    }
    surface.gradient *= vec2(size);
    surface.laplacian *= float(size.x) * float(size.y);
    return surface;
}

float TerrainReferenceRadius()
{
    return clamp(u_SampleRadius, 0.125, kMaximumReferenceRadius);
}

float SurfaceRadius()
{
    return max(TerrainReferenceRadius() / kMaskReferenceResolution, 1.0 / float(u_Resolution));
}

float MaximumSurfaceLevel()
{
    return max(floor(log2(float(u_Resolution))) - 2.0, 0.0);
}

float SurfaceLevel()
{
    return clamp(log2(SurfaceRadius() * float(u_Resolution)), 0.0, MaximumSurfaceLevel());
}

Surface SmoothSurface(vec2 uv)
{
    float level     = SurfaceLevel();
    int base        = int(level);
    float blend     = level - float(base);
    Surface surface = SurfaceAtLevel(uv, base);
    if (blend > 0.001) {
        Surface coarse    = SurfaceAtLevel(uv, base + 1);
        surface.height    = mix(surface.height, coarse.height, blend);
        surface.gradient  = mix(surface.gradient, coarse.gradient, blend);
        surface.laplacian = mix(surface.laplacian, coarse.laplacian, blend);
    }
    return surface;
}

float SmoothSurfaceHeight(vec2 uv)
{
    float level  = SurfaceLevel();
    int base     = int(level);
    float blend  = level - float(base);
    float height = SurfaceHeightAtLevel(uv, base);
    return blend > 0.001 ? mix(height, SurfaceHeightAtLevel(uv, base + 1), blend) : height;
}

vec2 TerrainGradient(vec2 uv)
{
    return SmoothSurface(uv).gradient / max(u_TileSize, 0.000001);
}

float SlopeEnergyAtLevel(vec2 uv, int level)
{
    ivec2 size        = textureSize(TerrainData, level);
    vec2 position     = uv * vec2(size) - 0.5;
    ivec2 base        = ivec2(floor(position));
    vec2 fraction     = position - vec2(base);
    bvec2 upperHalf   = greaterThanEqual(fraction, vec2(0.5));
    ivec2 start       = base - 2 + ivec2(upperHalf);
    vec2 edgeFraction = fraction + 0.5 - vec2(upperHalf);
    vec4 weightX      = SplineWeights(fraction.x);
    vec4 weightY      = SplineWeights(fraction.y);
    vec4 edgeX        = SplineWeights(edgeFraction.x);
    vec4 edgeY        = SplineWeights(edgeFraction.y);

    bool inside      = SplineInside(base, size);
    float energy     = 0.0;
    vec4 previousRow = vec4(0.0);
    for (int y = 0; y < 5; ++y) {
        vec4 row        = SurfaceRow(start + ivec2(0, y), size, level, inside);
        vec4 nextColumn = vec4(row.yzw, inside
                                            ? texelFetch(TerrainData, start + ivec2(4, y), level).r
                                            : SurfaceTexel(start + ivec2(4, y), size, level));
        vec4 changeX    = nextColumn - row;
        float rowWeight = upperHalf.y ? (y < 4 ? weightY[min(y, 3)] : 0.0) : (y > 0 ? weightY[max(y - 1, 0)] : 0.0);
        energy += dot(changeX * changeX, edgeX) * rowWeight;

        vec4 nodes   = upperHalf.x ? row : nextColumn;
        vec4 changeY = nodes - previousRow;
        if (y > 0)
            energy += dot(changeY * changeY, weightX) * edgeY[y - 1];
        previousRow = nodes;
    }
    return energy * float(size.x) * float(size.y);
}

float SlopeDegrees(vec2 uv)
{
    float level  = SurfaceLevel();
    int base     = int(level);
    float blend  = level - float(base);
    float energy = SlopeEnergyAtLevel(uv, base);
    if (blend > 0.001)
        energy = mix(energy, SlopeEnergyAtLevel(uv, base + 1), blend);
    return degrees(atan(sqrt(energy) / max(u_TileSize, 0.000001)));
}

float SlopeRampMask(float slope)
{
    float normalizedSlope = clamp(slope / 90.0, 0.0, 1.0);
    float minimum         = min(u_Range.x, u_Range.y);
    float maximum         = max(u_Range.x, u_Range.y);
    float feather         = clamp(u_EdgeFeather, 0.0, 0.5) * (maximum - minimum);
    float start           = minimum <= 0.0 ? 0.0 : minimum - feather;
    float end             = maximum >= 1.0 ? 1.0 : maximum + feather;
    float ramp            = smoothstep(start, max(end, start + 0.005), normalizedSlope);
    return u_Range.x <= u_Range.y ? ramp : 1.0 - ramp;
}

float CurvatureValue(vec2 uv)
{
    return -SmoothSurface(uv).laplacian * SurfaceRadius() / max(u_TileSize, 0.000001);
}

float CurvatureResponse(float curvature)
{
    return 1.0 - exp(-max(curvature, 0.0) * max(u_CurvatureSensitivity, 0.001) / 16.0);
}

float RoughnessAtLevel(vec2 uv, int level)
{
    ivec2 size    = textureSize(TerrainData, level);
    vec2 position = uv * vec2(size) - 0.5;
    ivec2 base    = ivec2(floor(position));
    vec2 fraction = position - vec2(base);
    vec4 weightX  = SplineWeights(fraction.x);
    vec4 weightY  = SplineWeights(fraction.y);
    vec4 slopeX   = SplineSlopes(fraction.x);
    vec4 slopeY   = SplineSlopes(fraction.y);
    bool inside   = SplineInside(base, size);

    mat4 heights;
    float mean    = 0.0;
    vec2 gradient = vec2(0.0);
    for (int y = 0; y < 4; ++y) {
        heights[y]   = SurfaceRow(base + ivec2(-1, y - 1), size, level, inside);
        float height = dot(heights[y], weightX);
        mean += height * weightY[y];
        gradient += vec2(dot(heights[y], slopeX) * weightY[y], height * slopeY[y]);
    }
    float variance = 0.0;
    vec4 planeX    = gradient.x * (vec4(-1.0, 0.0, 1.0, 2.0) - fraction.x);
    for (int y = 0; y < 4; ++y) {
        vec4 residual = heights[y] - mean - planeX - gradient.y * (float(y) - 1.0 - fraction.y);
        variance += dot(residual * residual, weightX) * weightY[y];
    }
    return sqrt(variance) * float(size.x);
}

float RoughnessValue(vec2 uv)
{
    float level     = SurfaceLevel();
    int base        = int(level);
    float blend     = level - float(base);
    float roughness = RoughnessAtLevel(uv, base);
    if (blend > 0.001)
        roughness = mix(roughness, RoughnessAtLevel(uv, base + 1), blend);
    return 1.0 - exp(-roughness * 6.0 / max(u_TileSize, 0.000001));
}

// How far the ground lies below its surroundings, averaged over widening areas and relative
// to their size. Positive in gullies and basins, negative on crests, zero on any plane.
float SurfaceDepthAtLevel(vec2 uv, int level, float ground)
{
    int highest = int(MaximumSurfaceLevel());
    float depth = 0.0;
    float total = 0.0;
    for (int coarse = level + 2; coarse <= min(level + 5, highest); coarse += 3) {
        depth += (SurfaceHeightAtLevel(uv, coarse) - ground) * float(textureSize(TerrainData, coarse).x);
        total += 1.0;
    }
    return total > 0.0 ? depth / (total * max(u_TileSize, 0.000001)) : 0.0;
}

float SurfaceDepth(vec2 uv, float ground)
{
    float level = SurfaceLevel();
    int base    = int(level);
    float blend = level - float(base);
    float depth = SurfaceDepthAtLevel(uv, base, ground);
    return blend > 0.001 ? mix(depth, SurfaceDepthAtLevel(uv, base + 1, ground), blend) : depth;
}

float AngleDistance(float a, float b)
{
    float wrapped = mod(a - b + 180.0, 360.0);
    if (wrapped < 0.0)
        wrapped += 360.0;
    return abs(wrapped - 180.0);
}

float DirectionMask(float angle)
{
    float width    = clamp(u_DirectionWidth, 0.0, 180.0);
    float distance = AngleDistance(angle, u_Direction);
    float softness = min(u_EdgeSoftness, width > 0.001 ? width * 0.5 : 5.0);
    return 1.0 - smoothstep(width, width + max(softness, 1.0), distance);
}

float PointSegmentDistance(vec2 point, vec2 start, vec2 end)
{
    vec2 direction      = end - start;
    float lengthSquared = dot(direction, direction);
    float amount        = lengthSquared > 1.0e-12 ? clamp(dot(point - start, direction) / lengthSquared, 0.0, 1.0) : 0.0;
    return distance(point, start + direction * amount);
}

float PointPathDistance(vec2 point)
{
    float result   = 1.0e20;
    int pointCount = clamp(u_PathPointsCount, 2, 16);
    for (int pointIndex = 0; pointIndex < 15; ++pointIndex) {
        if (pointIndex + 1 >= pointCount)
            break;
        result = min(result, PointSegmentDistance(point, u_PathPoints[pointIndex], u_PathPoints[pointIndex + 1]));
    }
    return result;
}

float LocalWetness(vec2 uv)
{
    Surface ground   = SmoothSurface(uv);
    float collecting = 1.0 / (1.0 + exp(-SurfaceDepth(uv, ground.height) * 10.0));
    vec2 slope       = ground.gradient / max(u_TileSize, 0.000001);
    return collecting / (1.0 + 0.35 * dot(slope, slope));
}

float AmbientCavity(vec2 uv)
{
    return 1.0 - exp(-max(SurfaceDepth(uv, SmoothSurfaceHeight(uv)), 0.0) * max(u_CavitySensitivity, 0.001) / 6.0);
}

float SpiralMask(vec2 uv)
{
    vec2 offset         = uv - u_Center;
    float radius        = length(offset);
    float angle         = atan(offset.y, offset.x);
    float arms          = max(u_SpiralArms, 1.0);
    float turns         = max(u_SpiralTurns, 0.0);
    float phase         = angle / TF3D_TWO_PI * arms + radius * turns - u_SpiralRotation / 360.0;
    float distanceToArm = abs(fract(phase + 0.5) - 0.5) * 2.0;
    float halfWidth     = clamp(u_SpiralThickness, 0.001, 0.5);
    float antiAlias     = max((arms + turns) / max(float(u_Resolution), 1.0), 0.0001);
    float softness      = max(u_SpiralSoftness, antiAlias);
    float mask          = 1.0 - smoothstep(halfWidth, halfWidth + softness, distanceToArm);
    return u_SpiralInvert != 0 ? 1.0 - mask : mask;
}

float GridMask(vec2 uv)
{
    vec2 gridPosition   = tf3d_rotation(-radians(u_GridRotation)) * (uv - u_Center) * max(u_GridCells, 1.0);
    vec2 distanceToLine = abs(fract(gridPosition + 0.5) - 0.5);
    float lineDistance  = min(distanceToLine.x, distanceToLine.y);
    float halfWidth     = clamp(u_GridThickness, 0.001, 0.5);
    float antiAlias     = max(max(u_GridCells, 1.0) / max(float(u_Resolution), 1.0), 0.0001);
    float softness      = max(u_GridSoftness, antiAlias);
    float mask          = 1.0 - smoothstep(halfWidth, halfWidth + softness, lineDistance);
    return u_GridInvert != 0 ? 1.0 - mask : mask;
}

float DotMask(vec2 uv)
{
    vec2 dotPosition    = tf3d_rotation(-radians(u_DotRotation)) * (uv - u_Center) * max(u_DotCells, 1.0);
    vec2 cellOffset     = fract(dotPosition + 0.5) - 0.5;
    float distanceToDot = length(cellOffset);
    float radius        = clamp(u_DotRadius, 0.001, 0.5);
    float antiAlias     = max(max(u_DotCells, 1.0) / max(float(u_Resolution), 1.0), 0.0001);
    float softness      = max(u_DotSoftness, antiAlias);
    float mask          = 1.0 - smoothstep(radius, radius + softness, distanceToDot);
    return u_DotInvert != 0 ? 1.0 - mask : mask;
}

struct MaskContext {
    ivec2 coordinate;
    vec2 uv;
};

/* TF3D_CALCULATED_MASK_MODULES */

float TerrainMask(ivec2 coordinate, vec2 uv)
{
    MaskContext context;
    context.coordinate = coordinate;
    context.uv         = uv;
    return evaluate(context);
}

const int kStrokeBoxSegments = TF3D_STROKE_BOX_SEGMENTS;

float distanceToBox(in vec2 uv, in vec4 box)
{
    return length(max(max(box.xy - uv, uv - box.zw), vec2(0.0f)));
}

float distanceToStroke(in vec2 uv, in ivec4 range, in float reach)
{
    if (range.y <= 0 || distanceToBox(uv, u_StrokeBoxes[range.z]) >= reach)
        return reach;
    if (range.y == 1)
        return length(uv - u_StrokePoints[range.x].xy);

    float closestDistance = reach;
    int segmentCount      = range.y - 1;
    for (int boxIndex = 1; boxIndex < range.w; ++boxIndex) {
        if (distanceToBox(uv, u_StrokeBoxes[range.z + boxIndex]) >= closestDistance)
            continue;
        int firstSegment = (boxIndex - 1) * kStrokeBoxSegments;
        int lastSegment  = min(firstSegment + kStrokeBoxSegments, segmentCount);
        for (int segmentIndex = firstSegment; segmentIndex < lastSegment; ++segmentIndex)
            closestDistance = min(closestDistance, PointSegmentDistance(uv,
                                                                        u_StrokePoints[range.x + segmentIndex].xy, u_StrokePoints[range.x + segmentIndex + 1].xy));
    }
    return closestDistance;
}

float strokeInfluence(in vec2 uv, in vec4 settings, in ivec4 range)
{
    float outerEdge     = max(settings.y, 0.000001f);
    float distanceValue = distanceToStroke(uv, range, outerEdge);
    if (distanceValue >= outerEdge)
        return 0.0f;
    float innerEdge = min(outerEdge * (1.0f - clamp(settings.z, 0.0f, 1.0f)), outerEdge - 0.5f / float(u_Resolution));
    float falloff   = smoothstep(innerEdge, outerEdge, distanceValue);
    return clamp(settings.x * (1.0f - falloff), 0.0f, 1.0f);
}

void main()
{
    ivec2 coordinate = ivec2(gl_GlobalInvocationID.xy);
    if (coordinate.x >= u_Resolution || coordinate.y >= u_Resolution)
        return;
    vec2 uv = (vec2(coordinate) + vec2(0.5)) / float(u_Resolution);

    float value = 0.0f;
    if (u_Mode >= 0) {
        const float calculatedValue = TerrainMask(coordinate, uv);
        value                       = u_AllowNegativeValues
                                          ? clamp(calculatedValue, -1.0f, 1.0f)
                                          : clamp(calculatedValue, 0.0f, 1.0f);
    }

    for (int strokeIndex = 0; strokeIndex < u_StrokeCount; ++strokeIndex) {
        vec4 settings   = u_StrokeSettings[strokeIndex];
        ivec4 range     = u_StrokeRanges[strokeIndex];
        float influence = strokeInfluence(uv, settings, range);
        if (influence <= 0.0f)
            continue;
        float target = settings.w > 1.5f && u_AllowNegativeValues
                           ? -1.0f
                           : (settings.w > 0.5f ? 0.0f : 1.0f);
        value        = mix(value, target, influence);
    }

    imageStore(u_MaskTexture, coordinate, vec4(value, 0.0, 0.0, 1.0));
}
