# Architecture

arc42 structure. Everything here is **planned** unless marked as built.

## 1. Goals

Correct images first, then speed shown with numbers and pictures.

## 2. Constraints

C++23 and CMake. CUDA is optional: the CPU build must work on any Linux machine and in CI, which has
no GPU. Development GPU is a consumer NVIDIA card.

## 3. Context

```mermaid
flowchart LR
  scene[Scene file and OBJ meshes] --> loader[Scene loader]
  loader --> bvh[BVH builder]
  bvh --> cpu[CPU backend: thread pool, tiles]
  bvh --> gpu[CUDA backend, optional]
  cpu --> film[Film: accumulate samples]
  gpu --> film
  film --> png[PNG output]
```

## 4. Solution strategy

- **Path tracing with Monte Carlo sampling.** Why: physically plausible light with one simple
  algorithm, at the cost of noise that falls with more samples.
- **BVH over triangles.** Why: turns each ray test from checking every triangle into checking a few,
  which is the difference between hours and seconds.
- **Tiles on a thread pool.** Why: each tile is independent, so threads never share writable data.
- **Shared scene format, separate backends.** The CPU code is the reference; the CUDA code must match it.
- **Per-pixel random streams** seeded from pixel and sample index, so results do not depend on
  thread scheduling.

## 5. Building blocks

| Module | Role |
|---|---|
| `math` | Vectors, rays, colours, sampling helpers |
| `geometry` | Spheres, triangles, intersection |
| `bvh` | Build with surface area heuristic, traverse |
| `material` | Diffuse, metal, dielectric, emissive |
| `scene` | Text scene parser and OBJ loader |
| `render_cpu` | Thread pool, tiles, integrator |
| `render_cuda` | Flattened BVH and kernels, optional target |
| `film` | Accumulation, tone mapping, PNG writing |

**Built so far (slice 1):** the build is split into three CMake targets. `lumenray_core` is a library
holding all renderer code (today only `version`). The `lumenray` program and the `lumenray_tests`
binary both link it, so tests exercise exactly the code the program runs. Strict warnings come from an
interface target, `lumenray_warnings`, so they apply to our code but not to GoogleTest.

## 6. Build and quality checks

| Check | Where | Why |
|---|---|---|
| Warnings as errors (`-Wall -Wextra -Wconversion …`) | Every build | Implicit number conversions are a classic source of renderer bugs |
| GoogleTest through CTest | `make test`, CI | Each test reported by name |
| Address and undefined-behaviour sanitizers | `make asan`, CI | Catches out-of-bounds reads and overflow at run time, which tests alone can miss |
| clang-format, clang-tidy | `make lint`, CI | Layout settled by a tool; tidy finds likely bugs warnings miss |

CI runs debug, sanitizer and release builds on Linux without a GPU.

## 7. Deployment

A command-line program. Benchmarks record CPU, GPU, driver, compiler and flags.

## 9. Decisions

| ADR | Decision |
|---|---|
| [0001](adr/0001-path-tracing-and-scene-format.md) | Path tracing; a small text scene format plus OBJ |
| [0002](adr/0002-bvh-layout.md) | BVH as a flat node array, at most 4 triangles per leaf |
| [0003](adr/0003-cuda-backend-and-tolerance.md) | Optional CUDA backend sharing maths with the CPU; `float`; match at PSNR ≥ 40 dB |
| [0004](adr/0004-dependencies.md) | Dependencies through CMake FetchContent, pinned to a commit |

## 10. Risks

CUDA inside WSL2 depends on the Windows driver; prove it in the feasibility gates before planning on it.
Floating-point differences between CPU and GPU mean "same image" needs a numeric tolerance.
