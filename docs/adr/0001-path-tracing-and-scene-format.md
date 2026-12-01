# 0001: Path tracing and a small text scene format

- **Status:** Accepted
- **Date:** 2026-12-01

## Problem

The renderer needs one way of computing light, and one way of describing what to render. Every later
slice (materials, BVH, threads, CUDA) builds on both, so they must be fixed before slice 1.

## Options

**Algorithm**

1. **Whitted ray tracing:** one ray per pixel, with sharp reflections and shadows only. Fast and simple,
   but no soft shadows, colour bleeding or indirect light, so images look artificial.
2. **Monte Carlo path tracing:** many random light paths per pixel, averaged. Physically based and
   simple to write; the cost is noise, which falls only as the square root of the sample count.
3. **Rasterisation:** how games draw. Very fast, but global light needs many separate tricks, and it
   teaches less about how light behaves.

**Scene format**

1. **Hard-coded scenes in C++**, as in the prototypes. No parser, but every change needs a rebuild and
   tests cannot share scenes.
2. **A small line-based text format** (`camera`, `material`, `sphere`, `mesh file.obj`), plus OBJ for
   triangle meshes.
3. **An existing format such as glTF or USD.** Realistic, but large libraries and far more surface
   than this project needs.

## Decision

**Path tracing** with cosine-weighted sampling of diffuse surfaces, and a **small text scene format
plus OBJ meshes**.

Evidence from the feasibility gates:

- Gate 1: a path-traced sphere scene rendered in 1.24 s on one thread, so the approach is fast enough
  to iterate on. The white furnace test returned an error of 0, which shows energy is conserved,
  though only weakly because that scene has no variance.
- Gate 2: rendering scaled to 7.95× on 16 threads, and every thread count gave an identical image. That
  is possible because each pixel owns its own random-number stream, seeded from the pixel's position.
- The per-pixel seed must be scrambled first. Sequential seeds gave visible streaks in the first render.

## Consequences

- Easier: one algorithm covers every material, and correctness can be tested against known answers
  (furnace test, reference images) instead of by eye.
- Easier: a text format keeps scenes readable in reviews, and the parser can report errors with line
  numbers (acceptance test 7).
- Harder: noise. Useful images need hundreds of samples per pixel, so speed matters from slice 1.
  Importance sampling and denoising are later scope (slices 9 and 10).
- Harder: the format is ours to document and keep stable.
- Would change if: a scene from an external tool became a requirement, which would favour glTF.
