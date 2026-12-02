# Build plan

Everything here is **planned**. A slice becomes fact only when its tests pass and its row in the
progress table is ticked.

## How to use this plan

One slice at a time, each on its own short-lived branch and pull request.

```text
Read docs/build-plan.md, docs/requirements.md and docs/architecture.md.
We are on slice <N>: <name>. Build only that slice.
Explain each decision and why before writing its code, including the C++ concepts and the maths
involved, in plain language.
Write the tests listed for the slice, and run them.
Update docs/architecture.md, the progress table here and CHANGELOG.md in the same change.
Write an ADR for any decision the slice says to record.
Stop when the slice's "done when" list is met, and tell me what to try by hand.
```

## Decisions before slice 1

| Decision | Recommendation | Record in |
|---|---|---|
| Algorithm and scene format | Decided: path tracing, a small text scene format plus OBJ | ADR 0001 |
| Dependencies | Decided: CMake FetchContent, GoogleTest pinned by commit | ADR 0004 |
| BVH layout | Decided: flat node array | ADR 0002 |
| GPU backend and tolerance | Decided: optional CUDA, PSNR ≥ 40 dB | ADR 0003 |
| Licence | Decided: MIT | `LICENSE` |

## Slice 0: feasibility prototype

Run the [feasibility gates](feasibility.md). **Done when** all are ticked or the CUDA fallback is
recorded, with results in `docs/benchmarks/`.

## Slice 1: skeleton and CI

CMake presets (debug, release, asan), warnings as errors, clang-format, clang-tidy. CI on Linux
without CUDA. **Done when** a fresh clone passes `make test` and CI is green.

## Slice 2: maths, rays and spheres

Vector maths, camera, sphere intersection, diffuse material, PNG output.
**Done when** acceptance tests 1 and 2 pass.

## Slice 3: materials and scene files

Metal, glass, emissive; scene parser with error line numbers; reference images.
**Done when** acceptance tests 3 and 7 pass.

## Slice 4: triangles and BVH

Triangle intersection, OBJ loading, BVH with surface area heuristic.
**Done when** acceptance test 4 passes and the mesh timing is recorded.

## Slice 5: multithreading and progressive output

Thread pool, tiles, per-pixel random streams, progressive PNG updates.
**Done when** acceptance test 5 passes and the scaling chart is recorded.

## Slice 6: CUDA backend

Flattened BVH, kernels, a build option that is off when no toolkit is found.
**Done when** acceptance test 6 passes locally and the CPU versus GPU benchmark is recorded.

## Slice 7: benchmarks and first release

`make bench`, README gallery of renders, updated architecture, changelog, tag `v0.1.0`.
**Done when** every acceptance test passes and the pre-publish checklist is complete.

## Later scope

| Slice | Adds | Evidence required |
|---|---|---|
| 8 | Textures and normal maps | Reference images |
| 9 | Importance sampling of lights | Noise at equal time, before and after |
| 10 | Denoiser | Visual comparison and error metric |
| 11 | SIMD ray packets on CPU | Samples per second before and after |

## Progress

| Slice | Status | Evidence |
|---|---|---|
| 0 Feasibility prototype | Done | All 5 gates passed ([feasibility](feasibility.md)); ADRs 0001 to 0003 |
| 1 Skeleton and CI | In progress | Local `make test`, `make asan` and `make lint` pass (2026-12-02); green CI to record |
| 2 Maths, rays and spheres | Not started | |
| 3 Materials and scene files | Not started | |
| 4 Triangles and BVH | Not started | |
| 5 Multithreading | Not started | |
| 6 CUDA backend | Not started | |
| 7 Benchmarks and first release | Not started | |
