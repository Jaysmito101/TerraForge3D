// Shared by the procedural erosion profiles. Their target surface depends only
// on the incoming terrain, and every iteration closes the same fraction of the
// remaining distance. All iterations therefore collapse into one evaluation:
//   bed(n) = target + (bed(0) - target) * (1 - rate)^n
#include "../../common/field_common.glsl"
#include "../common/noise.glsl"

const float TERRAIN_WIDTH = 9.5f;
const float APPROACH_RATE = 0.043f;

uniform float u_Relief;
uniform int u_Iterations;

float metresPerUnit()
{
    return u_Relief / max(tf3dFieldFullRange(), 0.00001f);
}

float elevation(ivec2 p)
{
    return (sampleInput(p) - tf3dFieldMinimum()) * metresPerUnit();
}

vec2 terrainUv(ivec2 p)
{
    return (vec2(p) + 0.5f) / float(u_Resolution);
}

void carve(ivec2 p, float bed, float cut)
{
    float progress = 1.0f - pow(1.0f - APPROACH_RATE, float(u_Iterations));
    writeOutput(p, sampleInput(p) - min(cut, max(bed, 0.0f)) * progress / metresPerUnit());
}
