// Logical coordinates stay local to the build volume. Only the surface SSBO
// wraps, so DDA rays still terminate at the logical boundary.
layout(push_constant) uniform VoxelWork {
    uvec4 batch; // phase, triangle count, job count, packed physical origin
    vec4 originCell;
} work;
uint voxelIndex(ivec3 cell) {
    uint offset = work.batch.w;
    uvec3 p = (uvec3(cell) + uvec3(offset, offset >> 6, offset >> 12)) & 63u;
    return p.x + 64u * (p.y + 64u * p.z);
}
