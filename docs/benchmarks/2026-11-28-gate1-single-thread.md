# Gate 1: minimal single-threaded tracer

**Date:** 2026-11-28. **Code:** `prototypes/01-spheres/main.cpp` (uncommitted prototype).
**Environment:** Ubuntu 26.04 under WSL2, g++ 15.2, `-std=c++23 -O2`, one thread on a 16-thread desktop CPU.

## Results

| Run | Resolution | Samples per pixel | Wall time | Result |
|---|---|---|---|---|
| `demo` (4 diffuse spheres, sky) | 400 × 225 | 128 | 1.24 s | PNG written, visually correct |
| `furnace` (albedo 0.5, uniform white sky) | 400 × 225 | 256 | 0.49 s | Mean 0.50000, error 0.00000, PASS |

## Findings

- **Bug found and fixed:** per-pixel random generators seeded as `seed × constant` produced sequences
  that were shifted copies of each other, visible as horizontal streaks. Scrambling the seed fixed it.
  This is why the architecture asks for independent per-pixel random streams.
- **Limitation of this furnace test:** with one convex diffuse sphere, every bounced ray escapes
  immediately, so every sample is exactly 0.5 and the test has no noise to average. It proves the
  diffuse maths and the escape path, not convergence. A stronger version (a sphere *enclosing* the
  camera, with many bounces, expected value 1.0) is left for slice 2.

## Gate status

Gate 1 passed, with the limitation above recorded.
