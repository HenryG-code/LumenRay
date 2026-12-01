// Feasibility prototype 03 (gate 4): does CUDA work here at all?
// Throwaway code (see docs/build-plan.md, slice 0).
//
// Build and run inside Ubuntu (WSL2), from this folder:
//   nvcc -std=c++20 -O2 -arch=sm_89 -o out/hello hello.cu
//   ./out/hello
//
// `.cu` files are C++ with a few CUDA additions, compiled by nvcc. nvcc splits the file in two:
// code marked __global__ is compiled for the GPU, everything else goes to the normal C++ compiler (g++).
// `-arch=sm_89` targets the RTX 40-series architecture ("Ada", compute capability 8.9).
//
// The mental model that matters:
// - The CPU ("host") and GPU ("device") have separate memory. Data must be copied across, and that
//   copy is often slower than the calculation itself.
// - A kernel runs the same function on thousands of threads at once. Each thread works out which
//   element is "its own" from its block and thread numbers. This is the same idea as the rows in
//   prototype 01, but with tens of thousands of workers instead of 16.

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cuda_runtime.h>
#include <vector>

// Every CUDA call returns an error code. Ignoring them is the classic mistake: the program carries on
// with garbage. This macro stops with the file, line and message instead.
#define CHECK(call)                                                                                  \
    do {                                                                                             \
        cudaError_t err_ = (call);                                                                   \
        if (err_ != cudaSuccess) {                                                                   \
            std::fprintf(stderr, "CUDA error %s at %s:%d\n", cudaGetErrorString(err_), __FILE__, __LINE__); \
            return 1;                                                                                \
        }                                                                                            \
    } while (0)

// The kernel: one thread per element. c[i] = a[i] * b[i] + sqrt(a[i]), a little real arithmetic.
__global__ void multiplyAdd(const float *a, const float *b, float *c, int n) {
    int i = blockIdx.x * blockDim.x + threadIdx.x;   // this thread's element number
    if (i < n) c[i] = a[i] * b[i] + sqrtf(a[i]);     // the last block may have spare threads: skip them
}

int main() {
    int runtime = 0, driver = 0, devices = 0;
    CHECK(cudaRuntimeGetVersion(&runtime));
    CHECK(cudaDriverGetVersion(&driver));
    CHECK(cudaGetDeviceCount(&devices));
    cudaDeviceProp p{};
    CHECK(cudaGetDeviceProperties(&p, 0));
    std::printf("CUDA runtime %d.%d, driver supports up to %d.%d, %d device(s)\n",
                runtime / 1000, (runtime % 1000) / 10, driver / 1000, (driver % 1000) / 10, devices);
    std::printf("GPU 0: %s, compute capability %d.%d, %d multiprocessors, %.1f GB memory\n",
                p.name, p.major, p.minor, p.multiProcessorCount, p.totalGlobalMem / 1e9);

    const int n = 1 << 24;                            // about 16.8 million elements
    std::vector<float> a(n), b(n), c(n);
    for (int i = 0; i < n; ++i) { a[i] = float(i % 1000); b[i] = 0.5f; }

    float *dA, *dB, *dC;                              // device pointers: only valid on the GPU
    CHECK(cudaMalloc(&dA, n * sizeof(float)));
    CHECK(cudaMalloc(&dB, n * sizeof(float)));
    CHECK(cudaMalloc(&dC, n * sizeof(float)));

    auto t0 = std::chrono::steady_clock::now();
    CHECK(cudaMemcpy(dA, a.data(), n * sizeof(float), cudaMemcpyHostToDevice));
    CHECK(cudaMemcpy(dB, b.data(), n * sizeof(float), cudaMemcpyHostToDevice));
    auto t1 = std::chrono::steady_clock::now();

    const int threads = 256, blocks = (n + threads - 1) / threads;   // round up so every element is covered
    multiplyAdd<<<blocks, threads>>>(dA, dB, dC, n);  // <<<blocks, threads per block>>> launches the kernel
    CHECK(cudaGetLastError());                        // catches a bad launch
    CHECK(cudaDeviceSynchronize());                   // launches are asynchronous: wait for the GPU to finish
    auto t2 = std::chrono::steady_clock::now();

    CHECK(cudaMemcpy(c.data(), dC, n * sizeof(float), cudaMemcpyDeviceToHost));
    auto t3 = std::chrono::steady_clock::now();
    CHECK(cudaFree(dA)); CHECK(cudaFree(dB)); CHECK(cudaFree(dC));

    // Check every answer against the CPU. GPU sqrtf may differ from the CPU in the last bit, so allow
    // a tiny tolerance. This "same result within a stated tolerance" idea is exactly what gate 5 needs.
    int wrong = 0;
    double worst = 0;
    for (int i = 0; i < n; ++i) {
        double expect = double(a[i]) * b[i] + std::sqrt(double(a[i]));
        double err = std::fabs(c[i] - expect) / std::max(1.0, std::fabs(expect));
        worst = std::max(worst, err);
        if (err > 1e-6) ++wrong;
    }
    auto ms = [](auto x, auto y) { return std::chrono::duration<double, std::milli>(y - x).count(); };
    std::printf("%d elements: copy to GPU %.2f ms, kernel %.2f ms, copy back %.2f ms\n", n, ms(t0, t1), ms(t1, t2), ms(t2, t3));
    std::printf("largest relative error vs CPU: %.2e -> %s\n", worst, wrong == 0 ? "PASS" : "FAIL");
    return wrong == 0 ? 0 : 1;
}
