uniform float u_SpillGrade;

// small slope so filled pits still drain
float spillRise(float level, float bed)
{
    return u_SpillGrade * cellSize() * mix(8.0f, 1.0f, smoothstep(0.0f, 0.12f, level - bed));
}
