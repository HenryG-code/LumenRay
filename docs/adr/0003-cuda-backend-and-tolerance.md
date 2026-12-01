# 0003: Optional CUDA backend, checked against the CPU by PSNR

- **Status:** Accepted
- **Date:** 2026-12-01

## Problem

The GPU should render the same images much faster. But a GPU result cannot be bit-identical to the CPU,
and not every machine (including CI) has an NVIDIA GPU. The project needs to decide how the two
backends relate, and what "the same image" means.

## Options

**Relationship between backends**

1. **Separate GPU code**, written independently. Free to optimise, but the two drift apart and bugs
   hide in whichever one is not tested.
2. **Shared maths in `__host__ __device__` functions**, compiled for both by `nvcc`, with the CPU build
   as the reference.
3. **A portable layer** (SYCL, Kokkos, OpenCL). Runs on more hardware, but adds a large dependency and
   hides the CUDA concepts this project exists to teach.

**Precision**

1. `double` everywhere, as on the CPU. 2. `float` in all per-ray work.

**What counts as matching**

1. Bit-identical. 2. Every pixel within a fixed difference. 3. An image-level measure (PSNR) with a
   threshold.

## Decision

- **Optional CUDA backend**, built only when a toolkit is found. The CPU build is the reference and must
  work on any Linux machine and in CI.
- **Shared `__host__ __device__` code** for the camera, random numbers, intersection and bounces, so
  both backends run the same maths.
- **`float` for all per-ray work.**
- **Match = PSNR of at least 40 dB** between the GPU and CPU images of the same scene and sample count.

Evidence:

- Gate 4: CUDA 13.3 works in WSL2 on the RTX 4060 with g++ 15. Copying data took about 74 ms against a
  2 ms kernel, so the scene and BVH are uploaded once and all ray work stays on the GPU.
- Gate 5: the GPU image matched the CPU at 77.4 dB, with 0.025% of colour values more than 1/255
  apart, identical across runs. 40 dB leaves a wide margin for fused multiply-add and the GPU's own
  `sinf` and `cosf`, which send an occasional path a slightly different way.
- Gate 5: one `double` division in the random-number generator made the GPU barely faster than the CPU.
  Consumer GPUs do 64-bit maths about 64× slower than 32-bit. With `float` throughout, a run on an
  otherwise idle GPU took 63 ms against 771 ms on 16 CPU threads.

## Consequences

- Easier: one source of truth for the maths, and acceptance test 6 is a single number.
- Easier: CI needs no GPU.
- Harder: shared code must avoid what the GPU lacks (exceptions, `std::vector`, virtual functions,
  recursion) and pass plain arrays such as the flat BVH (ADR 0002).
- Harder: `float` limits precision for very large scenes; acceptable for this project's scale.
- Open: the speed-up is not yet trustworthy. Repeated runs were slowed by Windows applications sharing
  the GPU, so the CPU versus GPU benchmark is re-measured on an idle GPU in slice 6 before it is quoted.
- Would change if: noticeable errors appeared in real scenes (raise precision locally), or non-NVIDIA
  hardware became a target (reconsider a portable layer).
