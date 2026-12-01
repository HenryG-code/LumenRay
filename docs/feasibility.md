# Feasibility gates

**Start here.** Work in `prototypes/`. All five gates have passed, and their decisions are recorded in ADRs
[0001](adr/0001-path-tracing-and-scene-format.md), [0002](adr/0002-bvh-layout.md) and
[0003](adr/0003-cuda-backend-and-tolerance.md). Slice 0 is done.

- [x] A minimal single-threaded tracer renders a sphere scene to a PNG, and the white furnace test passes
      ([result](benchmarks/2026-11-28-gate1-single-thread.md))
- [x] The same render on a thread pool is identical and the speed-up per core count is measured
      ([result](benchmarks/2026-11-30-gate2-thread-scaling.md))
- [x] A naive versus BVH comparison on a mesh of at least 100,000 triangles is measured
      ([result](benchmarks/2026-11-30-gate3-bvh.md))
- [x] A CUDA "hello kernel" builds and runs in the chosen environment (WSL2 or Ubuntu), with versions recorded
      ([result](benchmarks/2026-11-30-gate4-cuda-hello.md))
- [x] A tiny CUDA tracer matches the CPU image for one scene within a measured error
      ([result](benchmarks/2026-12-01-gate5-cuda-tracer.md); speed to be re-measured on an idle GPU)

Record results in `docs/benchmarks/` and decisions in ADRs 0001 to 0003. If the CUDA gates fail,
the project continues CPU-only and the GPU backend moves to later scope.
