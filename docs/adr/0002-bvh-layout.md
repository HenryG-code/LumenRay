# 0002: BVH as a flat node array

- **Status:** Accepted
- **Date:** 2026-12-01

## Problem

Testing every ray against every triangle is too slow for real meshes. A bounding volume hierarchy
(BVH), a tree of boxes around groups of triangles, lets a ray skip whole groups. The memory layout of
that tree must suit both the CPU and, later, the GPU.

## Options

1. **Pointer tree:** each node allocated separately, with pointers to its children. Natural in C++, but
   nodes scatter through memory, and pointers cannot be copied to the GPU as they are.
2. **Flat array of nodes:** all nodes in one `std::vector`. A node holds its box and either the index
   of its first child or a range of triangles. Children are found by index, not by pointer.
3. **Wider trees (4 or 8 children per node):** faster with SIMD, but more complex. That is a later
   optimisation, not a starting point.

How the tree is split is a separate choice: a **median split** on the longest axis is simple; the
**surface area heuristic (SAH)** estimates the cost of each split and usually gives faster traversal.

## Decision

**A flat array of nodes**, with at most 4 triangles per leaf, traversed with a small fixed-size stack
instead of recursion. The prototype splits at the median; slice 4 adds SAH and keeps it only if it
measures faster.

Evidence from gate 3, on a 104,000-triangle mesh:

- Brute force took 4.697 s for the test rays; the BVH took 0.003 s, about 1,600× faster.
- All test rays hit the same triangle at the same distance either way (0 mismatches), so the speed-up
  costs no correctness.
- A full path-traced render took 0.40 s, against an estimated 11 minutes without the BVH.

## Consequences

- Easier: the whole tree is one block of memory. It caches well on the CPU and can be copied to the GPU
  with a single copy, with no pointers to fix up (needed by ADR 0003).
- Easier: the stack-based loop has no recursion, which GPUs handle poorly.
- Harder: building in place needs care with index bookkeeping, and nodes cannot be added after build.
  Scenes are static, so this does not matter yet.
- Would change if: animated scenes needed refitting, or SIMD packets (slice 11) favoured a wider tree.
