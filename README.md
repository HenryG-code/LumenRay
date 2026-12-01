# LumenRay

A physically based path tracer in modern C++. It renders 3D scenes by following light rays as they
bounce, first on the CPU across all cores, then optionally on an NVIDIA GPU with CUDA.

**Status:** not started. Everything in `docs/` is planned, not proven.

## Why it exists

Rendering is a pure, measurable workload: the same scene must produce the same image, and every
speed-up can be shown as a number and a picture. It exercises C++ performance work (data layout,
SIMD-friendly maths, multithreading) and, later, GPU programming.

## What it will do

- Spheres, triangle meshes, diffuse, metal, glass and emissive materials
- A bounding volume hierarchy (BVH) so large meshes render in reasonable time
- Multithreaded tiled rendering with progressive output
- A CUDA backend producing the same image as the CPU within a stated tolerance
- A benchmark report: samples per second for each scene, CPU versus GPU

## Documentation

1. [Requirements](docs/requirements.md)
2. [Architecture](docs/architecture.md)
3. [Feasibility gates](docs/feasibility.md), start here
4. [Build plan](docs/build-plan.md)
5. [Threat model](docs/threat-model.md)

## Commands

Run `make help`. Commands are stubs until their slice is built.

## Licence

MIT. See [LICENSE](LICENSE).
