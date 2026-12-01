# Gate 4: CUDA hello kernel

**Date:** 2026-11-30. **Code:** `prototypes/03-cuda-hello/hello.cu` (uncommitted prototype).

## Environment

| Item | Version |
|---|---|
| OS | Ubuntu 26.04 under WSL2, using the Windows NVIDIA driver (no Linux driver installed) |
| CUDA toolkit | 13.3 (`nvcc` V13.3.73), from NVIDIA's `wsl-ubuntu` repository |
| Driver | Supports CUDA up to 13.3 |
| Host compiler | g++ 15.2, accepted by nvcc without workarounds |
| GPU | NVIDIA GeForce RTX 4060, compute capability 8.9, 24 multiprocessors, 8.6 GB |
| Build | `nvcc -std=c++20 -O2 -arch=sm_89` |

## Results

A multiply-add over 16.8 million floats, checked element by element against the CPU.

| Step | Time |
|---|---|
| Copy 2 × 64 MB to the GPU | 68.36 ms |
| Kernel | 2.36 ms |
| Copy 64 MB back | 5.46 ms |
| Largest relative error versus CPU | 5.7 × 10⁻⁸, PASS |

Single run. The first copy also includes one-off GPU start-up cost, so it overstates transfer time.

## Findings

- CUDA works in WSL2 on this machine; the CPU-only fallback is not needed.
- **Copying dominated:** the calculation took about 2 ms, moving the data about 74 ms. For the tracer
  this means uploading the scene and BVH once, and keeping all ray work on the GPU.
- GPU and CPU agree to within single-precision rounding, which sets expectations for gate 5's tolerance.

## Gate status

Gate 4 passed.
