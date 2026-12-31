// Requires bed.glsl. Vary the reach of a moving layer over the whole range so
// that deposits do not repeat at fixed intervals. Both endpoints of an edge
// must use the same distance within a step.
int layerStride(int span, int seed)
{
    if (u_Step % 4 == 3) {
        return 1;
    }
    return 1 + int(tf3d_hash(uint(u_Step + seed)) % uint(span));
}
