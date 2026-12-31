// Labels joined water. A cell stores its own number or a smaller one from the
// same water, so following the numbers ends at the smallest.

const uint OPEN_SEA = 0u;

layout(r32ui, binding = 0) coherent uniform uimage2D u_Group;

uint numberOf(ivec2 p)
{
    return uint(p.y * u_Resolution + p.x) + 1u;
}

ivec2 cellOf(uint number)
{
    int index = int(number - 1u);
    return ivec2(index % u_Resolution, index / u_Resolution);
}

uint parentOf(uint number)
{
    return number == OPEN_SEA ? OPEN_SEA : imageLoad(u_Group, cellOf(number)).r;
}

uint findGroup(uint number)
{
    uint parent = parentOf(number);
    while (parent != number) {
        uint next = parentOf(parent);
        // shorten the chain for later visits
        if (next != parent) {
            imageAtomicMin(u_Group, cellOf(number), next);
        }
        number = parent;
        parent = next;
    }
    return number;
}
