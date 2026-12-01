// Feasibility prototype 04 (gate 5): the gate 1 sphere scene, rendered on the CPU and on the GPU from
// the *same* source code, then compared pixel by pixel. Throwaway code (docs/build-plan.md, slice 0).
//
// Build and run inside Ubuntu (WSL2), from this folder:
//   nvcc -std=c++20 -O2 -arch=sm_89 -o out/tracer tracer.cu
//   ./out/tracer
//
// Key idea: functions marked `__host__ __device__` are compiled twice by nvcc, once for the CPU and
// once for the GPU. The maths, the random numbers and the bounce logic are written once and shared.
// Only two things differ: how pixels are handed out (CPU threads vs a CUDA kernel), and where the
// image lives in memory.
//
// Why `float` instead of `double` like prototype 01: consumer GPUs such as the RTX 4060 do 64-bit
// maths about 64 times slower than 32-bit. Real-time and GPU renderers use float almost everywhere.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cuda_runtime.h>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#define HD __host__ __device__   // "compile this for both the CPU and the GPU"

#define CHECK(call)                                                                                   \
    do {                                                                                              \
        cudaError_t err_ = (call);                                                                    \
        if (err_ != cudaSuccess) {                                                                    \
            std::fprintf(stderr, "CUDA error %s at %s:%d\n", cudaGetErrorString(err_), __FILE__, __LINE__); \
            std::exit(1);                                                                             \
        }                                                                                             \
    } while (0)

// ---------- Shared code: runs on both CPU and GPU ----------
struct Vec3 {
    float x = 0, y = 0, z = 0;
    HD Vec3 operator+(Vec3 o) const { return {x + o.x, y + o.y, z + o.z}; }
    HD Vec3 operator-(Vec3 o) const { return {x - o.x, y - o.y, z - o.z}; }
    HD Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    HD Vec3 operator*(Vec3 o) const { return {x * o.x, y * o.y, z * o.z}; }
};
HD inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
HD inline Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
HD inline Vec3 normalize(Vec3 v) { return v * (1.0f / sqrtf(dot(v, v))); }

struct Ray { Vec3 origin, dir; };
struct Sphere { Vec3 centre; float radius; Vec3 albedo; };

struct Rng {   // the same SplitMix64 generator, seeded per pixel, so CPU and GPU draw the same numbers
    std::uint64_t state;
    HD explicit Rng(std::uint64_t seed) : state(seed) { state = next(); }   // scramble the seed (gate 1 bug)
    HD std::uint64_t next() {
        std::uint64_t z = (state += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    // Top 24 bits -> a float in [0, 1). First version converted through `double` here, which made
    // the GPU barely faster than the CPU: this card does 64-bit maths about 64 times slower.
    HD float nextf() { return float(next() >> 40) * 0x1.0p-24f; }
};

HD bool intersect(const Sphere &s, const Ray &r, float tMax, float &tOut) {
    Vec3 oc = r.origin - s.centre;
    float b = dot(oc, r.dir), c = dot(oc, oc) - s.radius * s.radius, disc = b * b - c;
    if (disc < 0) return false;
    float sq = sqrtf(disc), t = -b - sq;
    if (t <= 1e-4f || t >= tMax) { t = -b + sq; if (t <= 1e-4f || t >= tMax) return false; }
    tOut = t;
    return true;
}

HD Vec3 trace(Ray r, const Sphere *scene, int count, Rng &rng) {
    Vec3 throughput{1, 1, 1};
    for (int depth = 0; depth < 50; ++depth) {
        float best = 1e30f; int hit = -1;
        for (int i = 0; i < count; ++i) { float t; if (intersect(scene[i], r, best, t)) { best = t; hit = i; } }
        if (hit < 0) {
            float t = 0.5f * (r.dir.y + 1);
            return throughput * (Vec3{1, 1, 1} * (1 - t) + Vec3{0.5f, 0.7f, 1.0f} * t);
        }
        Vec3 p = r.origin + r.dir * best, n = (p - scene[hit].centre) * (1.0f / scene[hit].radius);
        throughput = throughput * scene[hit].albedo;
        float u1 = rng.nextf(), u2 = rng.nextf(), rr = sqrtf(u1), phi = 6.2831853f * u2;
        Vec3 a = fabsf(n.x) > 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
        Vec3 t = normalize(cross(a, n)), bt = cross(n, t);
        r = {p + n * 1e-4f, normalize(t * (rr * cosf(phi)) + bt * (rr * sinf(phi)) + n * sqrtf(1 - u1))};
    }
    return {};
}

// One pixel, start to finish. Both the CPU loop and the GPU kernel call exactly this.
HD Vec3 renderPixel(int x, int y, int W, int H, int SPP, const Sphere *scene, int count) {
    Rng rng(std::uint64_t(y) * W + x);
    float viewH = 2.0f, viewW = viewH * W / H;
    Vec3 sum{};
    for (int s = 0; s < SPP; ++s) {
        float u = (x + rng.nextf()) / W - 0.5f, v = 0.5f - (y + rng.nextf()) / H;
        sum = sum + trace({{0, 0, 0.6f}, normalize({u * viewW, v * viewH, -1.6f})}, scene, count, rng);
    }
    return sum * (1.0f / SPP);
}

// ---------- The kernel ----------
// Launched as a 2D grid of 16 x 16 thread blocks laid over the image. Each GPU thread renders exactly
// one pixel: it works out its (x, y) from which block it is in and its position inside that block.
__global__ void renderKernel(Vec3 *img, int W, int H, int SPP, const Sphere *scene, int count) {
    int x = blockIdx.x * blockDim.x + threadIdx.x;
    int y = blockIdx.y * blockDim.y + threadIdx.y;
    if (x >= W || y >= H) return;                 // edge blocks hang over the image: those threads do nothing
    img[y * W + x] = renderPixel(x, y, W, H, SPP, scene, count);
}

// ---------- CPU side ----------
std::vector<Vec3> renderCpu(int W, int H, int SPP, const std::vector<Sphere> &scene) {
    std::vector<Vec3> img(std::size_t(W) * H);
    std::atomic<int> next{0};
    auto worker = [&] {
        for (int y; (y = next.fetch_add(1)) < H;)
            for (int x = 0; x < W; ++x) img[y * W + x] = renderPixel(x, y, W, H, SPP, scene.data(), int(scene.size()));
    };
    std::vector<std::jthread> pool;
    for (unsigned t = 1; t < std::thread::hardware_concurrency(); ++t) pool.emplace_back(worker);
    worker();
    return img;
}

std::vector<Vec3> renderGpu(int W, int H, int SPP, const std::vector<Sphere> &scene, double &kernelMs) {
    Sphere *dScene; Vec3 *dImg;
    CHECK(cudaMalloc(&dScene, scene.size() * sizeof(Sphere)));
    CHECK(cudaMalloc(&dImg, std::size_t(W) * H * sizeof(Vec3)));
    CHECK(cudaMemcpy(dScene, scene.data(), scene.size() * sizeof(Sphere), cudaMemcpyHostToDevice)); // upload once

    dim3 block(16, 16), grid((W + 15) / 16, (H + 15) / 16);
    cudaEvent_t start, stop;                       // GPU-side timers: measure the kernel alone
    CHECK(cudaEventCreate(&start)); CHECK(cudaEventCreate(&stop));
    CHECK(cudaEventRecord(start));
    renderKernel<<<grid, block>>>(dImg, W, H, SPP, dScene, int(scene.size()));
    CHECK(cudaGetLastError());
    CHECK(cudaEventRecord(stop));
    CHECK(cudaEventSynchronize(stop));
    float ms; CHECK(cudaEventElapsedTime(&ms, start, stop)); kernelMs = ms;

    std::vector<Vec3> img(std::size_t(W) * H);
    CHECK(cudaMemcpy(img.data(), dImg, img.size() * sizeof(Vec3), cudaMemcpyDeviceToHost));
    CHECK(cudaFree(dScene)); CHECK(cudaFree(dImg));
    return img;
}

// ---------- Output ----------
std::uint32_t crc32(const std::uint8_t *d, std::size_t n, std::uint32_t c = 0xFFFFFFFFu) {
    for (std::size_t i = 0; i < n; ++i) { c ^= d[i]; for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & -(c & 1u)); }
    return c;
}
void writePng(const std::string &path, int w, int h, const std::vector<std::uint8_t> &rgb) {
    std::vector<std::uint8_t> raw;
    for (int y = 0; y < h; ++y) { raw.push_back(0); raw.insert(raw.end(), rgb.begin() + y * w * 3, rgb.begin() + (y + 1) * w * 3); }
    std::vector<std::uint8_t> z = {0x78, 0x01};
    std::uint32_t a = 1, b = 0;
    for (auto v : raw) { a = (a + v) % 65521; b = (b + a) % 65521; }
    for (std::size_t i = 0; i < raw.size(); i += 65535) {
        std::uint16_t len = std::uint16_t(std::min<std::size_t>(65535, raw.size() - i));
        z.push_back(i + len >= raw.size());
        z.push_back(len & 0xFF); z.push_back(len >> 8); z.push_back(~len & 0xFF); z.push_back((~len >> 8) & 0xFF);
        z.insert(z.end(), raw.begin() + i, raw.begin() + i + len);
    }
    std::uint32_t adler = (b << 16) | a;
    for (int s = 24; s >= 0; s -= 8) z.push_back((adler >> s) & 0xFF);
    std::ofstream f(path, std::ios::binary);
    auto be32 = [&](std::uint32_t v) { for (int s = 24; s >= 0; s -= 8) f.put(char((v >> s) & 0xFF)); };
    auto chunk = [&](const char *type, const std::vector<std::uint8_t> &data) {
        std::vector<std::uint8_t> td(type, type + 4); td.insert(td.end(), data.begin(), data.end());
        be32(std::uint32_t(data.size())); f.write(reinterpret_cast<const char *>(td.data()), td.size());
        be32(crc32(td.data(), td.size()) ^ 0xFFFFFFFFu);
    };
    f.write("\x89PNG\r\n\x1a\n", 8);
    std::vector<std::uint8_t> ihdr;
    for (std::uint32_t v : {std::uint32_t(w), std::uint32_t(h)}) for (int s = 24; s >= 0; s -= 8) ihdr.push_back((v >> s) & 0xFF);
    ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0});
    chunk("IHDR", ihdr); chunk("IDAT", z); chunk("IEND", {});
}
std::uint8_t toByte(float v) { v = std::pow(std::clamp(v, 0.0f, 1.0f), 1 / 2.2f); return std::uint8_t(v * 255 + 0.5f); }
std::vector<std::uint8_t> toBytes(const std::vector<Vec3> &img) {
    std::vector<std::uint8_t> rgb;
    for (auto c : img) { rgb.push_back(toByte(c.x)); rgb.push_back(toByte(c.y)); rgb.push_back(toByte(c.z)); }
    return rgb;
}

int main(int argc, char **argv) {
    const int W = 800, H = 450, SPP = 256;
    const int repeats = argc > 1 ? std::atoi(argv[1]) : 1;   // `./out/tracer 10` times the GPU 10 times
    std::vector<Sphere> scene = {{{0, -100.5f, -1}, 100, {0.8f, 0.8f, 0.0f}},
                                 {{0, 0, -1}, 0.5f, {0.7f, 0.3f, 0.3f}},
                                 {{-1.05f, 0, -1.2f}, 0.5f, {0.3f, 0.5f, 0.8f}},
                                 {{1.05f, 0, -1.2f}, 0.5f, {0.8f, 0.8f, 0.8f}}};

    double warm; renderGpu(16, 16, 1, scene, warm);   // wake the GPU first so start-up cost is not timed

    auto t0 = std::chrono::steady_clock::now();
    auto cpu = renderCpu(W, H, SPP, scene);
    double cpuMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();

    double kernelMs = 0, gpuMs = 0;
    std::vector<Vec3> gpu;
    std::vector<double> kernelTimes;
    for (int r = 0; r < repeats; ++r) {
        t0 = std::chrono::steady_clock::now();
        gpu = renderGpu(W, H, SPP, scene, kernelMs);
        gpuMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        kernelTimes.push_back(kernelMs);
    }
    if (repeats > 1) {
        std::printf("kernel times (ms):");
        for (double k : kernelTimes) std::printf(" %.0f", k);
        std::sort(kernelTimes.begin(), kernelTimes.end());
        std::printf("\nmedian %.1f ms, fastest %.1f ms, slowest %.1f ms\n", kernelTimes[repeats / 2], kernelTimes.front(), kernelTimes.back());
    }

    writePng("out/cpu.png", W, H, toBytes(cpu));
    writePng("out/gpu.png", W, H, toBytes(gpu));

    // Compare in linear light. Tiny rounding differences (the GPU fuses multiply-add into one step and
    // has its own sinf/cosf) can send an individual bounce a slightly different way, so a few pixels
    // differ by more than rounding. What matters is that the images agree overall.
    double sumAbs = 0, sumSq = 0, worst = 0;
    int bigDiff = 0;
    for (std::size_t i = 0; i < cpu.size(); ++i)
        for (float d : {cpu[i].x - gpu[i].x, cpu[i].y - gpu[i].y, cpu[i].z - gpu[i].z}) {
            double a = std::fabs(d);
            sumAbs += a; sumSq += a * a; worst = std::max(worst, a);
            if (a > 1.0 / 255) ++bigDiff;
        }
    double n = 3.0 * cpu.size(), mae = sumAbs / n, psnr = 10 * std::log10(1.0 / (sumSq / n));
    bool pass = psnr >= 40.0;   // the tolerance this gate sets; see docs/benchmarks

    std::printf("%d x %d, %d samples per pixel (%.1f million paths)\n", W, H, SPP, double(W) * H * SPP / 1e6);
    std::printf("CPU, 16 threads   %8.1f ms\n", cpuMs);
    std::printf("GPU, kernel only  %8.1f ms\n", kernelMs);
    std::printf("GPU, with copies  %8.1f ms   (%.1fx faster than the CPU)\n", gpuMs, cpuMs / gpuMs);
    std::printf("mean abs error %.2e, worst %.3f, PSNR %.1f dB, values off by > 1/255: %d of %.0f (%.3f%%)\n",
                mae, worst, psnr, bigDiff, n, 100 * bigDiff / n);
    std::printf("%s (tolerance: PSNR >= 40 dB)\n", pass ? "PASS" : "FAIL");
    return pass ? 0 : 1;
}
