# Requirements

Planned. Each acceptance test becomes true only when it runs green.

## User journeys

1. A user renders a scene file to a PNG at a chosen resolution and sample count.
2. A user watches the image refine progressively while it renders.
3. A user loads a triangle mesh (OBJ) and renders it in seconds, not hours.
4. A user switches to the GPU backend and gets the same picture, faster.
5. An engineer runs the benchmark and compares backends and versions.

## Invariants

- **Determinism:** a fixed seed, scene and sample count give the same image on the same backend.
- **Energy conservation:** no material reflects more light than it receives.
- **Unbiased convergence:** more samples reduce noise without shifting the average brightness.

## Acceptance tests

1. Unit tests for vector maths, ray-sphere and ray-triangle intersection, including edge cases.
2. A white furnace test: a diffuse sphere inside uniform light renders at the expected brightness.
3. Reference scenes compared with committed images within a stated error metric.
4. BVH and brute-force intersection agree on random rays.
5. The multithreaded render equals the single-threaded render for the same seed.
6. The CUDA render matches the CPU render within the stated tolerance.
7. Malformed scene files are rejected with a line number, never crash.

## Out of scope for the first release

Real-time rendering, a GUI editor, textures beyond simple colours, denoising.
