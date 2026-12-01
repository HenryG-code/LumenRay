// Feasibility prototype 01: a minimal path tracer, single-threaded (gate 1) then multithreaded (gate 2).
// Throwaway code (see docs/build-plan.md, slice 0). One file, no libraries, so every line is visible.
//
// Build and run inside Ubuntu (WSL2):
//   g++ -std=c++23 -O2 -Wall -Wextra -o out/trace main.cpp
//   ./out/trace demo    out/demo.png    # a small scene, on all CPU threads
//   ./out/trace furnace out/furnace.png # the white furnace test, prints PASS or FAIL
//   ./out/trace scaling                 # gate 2: 1 to 16 threads, checks the images are identical
//
// Big idea: for each pixel, shoot a ray from the camera into the scene. When it hits a surface,
// bounce it in a random direction and keep going until it escapes to the sky. The colour the ray
// carries back is one *sample*. Averaging many samples per pixel turns the noise into a clean image.
// That averaging of random samples is called Monte Carlo integration.

#include <algorithm>
#include <atomic>
#include <thread>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

// ---------- 1. Vector maths ----------
// A plain struct with value semantics: copying a Vec3 copies three doubles, cheap and safe.
// `constexpr` lets the compiler evaluate these at compile time when the inputs are known.
struct Vec3 {
    double x = 0, y = 0, z = 0;
    constexpr Vec3 operator+(Vec3 o) const { return {x + o.x, y + o.y, z + o.z}; }
    constexpr Vec3 operator-(Vec3 o) const { return {x - o.x, y - o.y, z - o.z}; }
    constexpr Vec3 operator*(double s) const { return {x * s, y * s, z * s}; }
    constexpr Vec3 operator*(Vec3 o) const { return {x * o.x, y * o.y, z * o.z}; } // per-channel, for colours
    constexpr Vec3 &operator+=(Vec3 o) { x += o.x; y += o.y; z += o.z; return *this; }
};
constexpr double dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
constexpr Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline Vec3 normalize(Vec3 v) { return v * (1.0 / std::sqrt(dot(v, v))); }

struct Ray { Vec3 origin, dir; }; // dir is always unit length

// ---------- 2. Random numbers ----------
// Each pixel gets its own generator seeded from its index, so the image never depends on the order
// pixels are drawn in. That matters later: threads will draw pixels in an unpredictable order.
struct Rng {
    std::uint64_t state;
    // Scramble the seed first. Bug found in the first render: using `seed * constant` directly made
    // pixel N's sequence equal pixel N-1's sequence shifted by one step, so neighbouring pixels got
    // nearly the same "random" numbers and the image showed horizontal streaks.
    explicit Rng(std::uint64_t seed) : state(seed) { state = std::uint64_t(next() * 0x1.0p64); next(); }
    double next() { // SplitMix64, then keep the top 53 bits as a double in [0, 1)
        std::uint64_t z = (state += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return double((z ^ (z >> 31)) >> 11) * 0x1.0p-53;
    }
};

// ---------- 3. Geometry ----------
struct Sphere { Vec3 centre; double radius; Vec3 albedo; }; // albedo: fraction of light reflected per channel

struct Hit { double t; Vec3 point, normal; const Sphere *sphere; };

// Solve |origin + t*dir - centre|^2 = r^2 for the nearest t in (tMin, tMax). A quadratic in t.
std::optional<Hit> intersect(const Sphere &s, const Ray &r, double tMin, double tMax) {
    Vec3 oc = r.origin - s.centre;
    double b = dot(oc, r.dir);              // half of the usual "b", since dir is unit length
    double c = dot(oc, oc) - s.radius * s.radius;
    double disc = b * b - c;
    if (disc < 0) return std::nullopt;      // the ray misses
    double sq = std::sqrt(disc);
    double t = -b - sq;                     // nearer root first
    if (t <= tMin || t >= tMax) { t = -b + sq; if (t <= tMin || t >= tMax) return std::nullopt; }
    Vec3 p = r.origin + r.dir * t;
    return Hit{t, p, (p - s.centre) * (1.0 / s.radius), &s};
}

std::optional<Hit> intersectScene(const std::vector<Sphere> &scene, const Ray &r) {
    std::optional<Hit> best;
    double closest = 1e30;
    for (const auto &s : scene)             // brute force: test every object (a BVH replaces this later)
        if (auto h = intersect(s, r, 1e-6, closest)) { closest = h->t; best = h; }
    return best;
}

// ---------- 4. Light transport ----------
// Cosine-weighted direction around normal n. For a diffuse (Lambertian) surface this choice makes
// the maths collapse: each bounce simply multiplies the carried light by the albedo.
Vec3 sampleCosineHemisphere(Vec3 n, Rng &rng) {
    double u1 = rng.next(), u2 = rng.next();
    double r = std::sqrt(u1), phi = 2 * M_PI * u2;
    Vec3 a = std::fabs(n.x) > 0.9 ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
    Vec3 t = normalize(cross(a, n)), bt = cross(n, t);   // a local frame around the normal
    return normalize(t * (r * std::cos(phi)) + bt * (r * std::sin(phi)) + n * std::sqrt(1 - u1));
}

using Sky = Vec3 (*)(Vec3 dir); // function pointer: what light arrives from a direction with no object

Vec3 trace(Ray r, const std::vector<Sphere> &scene, Sky sky, Rng &rng) {
    Vec3 throughput{1, 1, 1};               // how much of the light found later still reaches the camera
    for (int depth = 0; depth < 50; ++depth) {
        auto hit = intersectScene(scene, r);
        if (!hit) return throughput * sky(r.dir);
        throughput = throughput * hit->sphere->albedo;
        // Nudge the new origin off the surface so the ray does not hit the same point again ("acne").
        r = {hit->point + hit->normal * 1e-6, sampleCosineHemisphere(hit->normal, rng)};
    }
    return {};                              // gave up: treat as black (a small, known bias)
}

// ---------- 5. Image output ----------
// A minimal PNG writer: "stored" (uncompressed) deflate blocks, so no zlib is needed.
std::uint32_t crc32(const std::uint8_t *d, std::size_t n, std::uint32_t c = 0xFFFFFFFFu) {
    for (std::size_t i = 0; i < n; ++i) { c ^= d[i]; for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & -(c & 1u)); }
    return c;
}
void writePng(const std::string &path, int w, int h, const std::vector<std::uint8_t> &rgb) {
    std::vector<std::uint8_t> raw;          // each row is prefixed with filter type 0 (none)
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
    ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0}); // 8-bit, RGB, no interlace
    chunk("IHDR", ihdr); chunk("IDAT", z); chunk("IEND", {});
}

// Linear light to display value: gamma 2.2 approximates how screens map numbers to brightness.
std::uint8_t toByte(double v) { v = std::pow(std::clamp(v, 0.0, 1.0), 1 / 2.2); return std::uint8_t(v * 255 + 0.5); }

// ---------- 6. Scenes and the main loop ----------
Vec3 skyGradient(Vec3 d) { double t = 0.5 * (d.y + 1); return Vec3{1, 1, 1} * (1 - t) + Vec3{0.5, 0.7, 1.0} * t; }
Vec3 skyUniform(Vec3) { return {1, 1, 1}; }

struct Scene { std::vector<Sphere> spheres; Sky sky; };

Scene makeScene(const std::string &name) {
    if (name == "furnace")
        // White furnace test: a grey sphere in uniform white light. The sphere is convex, so every
        // bounced ray escapes and the sphere's brightness must equal its albedo exactly (0.5 here).
        return {{{{0, 0, -1}, 0.5, {0.5, 0.5, 0.5}}}, skyUniform};
    return {{{{0, -100.5, -1}, 100, {0.8, 0.8, 0.0}},   // a huge sphere as the ground
             {{0, 0, -1}, 0.5, {0.7, 0.3, 0.3}},
             {{-1.05, 0, -1.2}, 0.5, {0.3, 0.5, 0.8}},
             {{1.05, 0, -1.2}, 0.5, {0.8, 0.8, 0.8}}},
            skyGradient};
}

// Render into linear colours (not yet converted to bytes), using `threads` worker threads.
//
// How the work is shared: an atomic counter hands out rows. Each thread repeatedly takes the next
// unclaimed row, renders it, and writes only into that row's part of the image. Why this design:
// - No two threads ever write the same memory, so no locks are needed and there is no data race.
// - Rows differ in cost (sky rows are cheap, sphere rows expensive). Taking rows one at a time
//   keeps every thread busy until the end, instead of one thread getting all the slow rows.
// - Every pixel's random numbers depend only on its own position, so the result is identical
//   whichever thread renders which row, and in whatever order.
std::vector<Vec3> render(const Scene &scene, int W, int H, int SPP, int threads) {
    const double viewH = 2.0, viewW = viewH * W / H;
    std::vector<Vec3> img(std::size_t(W) * H);
    std::atomic<int> nextRow{0};

    auto worker = [&] {
        for (int y; (y = nextRow.fetch_add(1)) < H;)   // fetch_add: read and increment in one indivisible step
            for (int x = 0; x < W; ++x) {
                Rng rng(std::uint64_t(y) * W + x);
                Vec3 sum{};
                for (int s = 0; s < SPP; ++s) {        // jitter inside the pixel: free anti-aliasing
                    double u = (x + rng.next()) / W - 0.5, v = 0.5 - (y + rng.next()) / H;
                    sum += trace({{0, 0, 0.6}, normalize({u * viewW, v * viewH, -1.6})}, scene.spheres, scene.sky, rng);
                }
                img[std::size_t(y) * W + x] = sum * (1.0 / SPP);
            }
    };

    {
        // std::jthread joins automatically when it goes out of scope, so leaving this block waits
        // for every thread to finish. That is RAII: cleanup tied to an object's lifetime.
        std::vector<std::jthread> pool;
        for (int t = 1; t < threads; ++t) pool.emplace_back(worker);
        worker();                                      // the main thread works too
    }
    return img;
}

std::vector<std::uint8_t> toBytes(const std::vector<Vec3> &img) {
    std::vector<std::uint8_t> rgb;
    rgb.reserve(img.size() * 3);
    for (auto c : img) { rgb.push_back(toByte(c.x)); rgb.push_back(toByte(c.y)); rgb.push_back(toByte(c.z)); }
    return rgb;
}

double secondsSince(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

int main(int argc, char **argv) {
    std::string mode = argc > 1 ? argv[1] : "demo";

    if (mode == "scaling") {
        // Gate 2: render the same image with 1, 2, 4, 8 and 16 threads. Each must equal the
        // single-threaded image byte for byte, and the timings show how well the work spreads.
        const int W = 800, H = 450, SPP = 64;
        Scene scene = makeScene("demo");
        std::vector<std::uint8_t> reference;
        double baseline = 0;
        bool allSame = true;
        std::printf("threads  seconds  speed-up  identical\n");
        for (int threads : {1, 2, 4, 8, 16}) {
            auto t0 = std::chrono::steady_clock::now();
            auto rgb = toBytes(render(scene, W, H, SPP, threads));
            double secs = secondsSince(t0);
            if (threads == 1) { reference = rgb; baseline = secs; }
            bool same = rgb == reference;
            allSame = allSame && same;
            std::printf("%7d  %7.2f  %7.2fx  %s\n", threads, secs, baseline / secs, same ? "yes" : "NO");
        }
        std::printf("%s\n", allSame ? "PASS: every thread count gave the identical image" : "FAIL: images differ");
        return allSame ? 0 : 1;
    }

    std::string out = argc > 2 ? argv[2] : "out/" + mode + ".png";
    int threads = argc > 3 ? std::stoi(argv[3]) : int(std::thread::hardware_concurrency());
    const int W = 400, H = 225, SPP = mode == "furnace" ? 256 : 128; // samples per pixel

    auto t0 = std::chrono::steady_clock::now();
    auto img = render(makeScene(mode), W, H, SPP, threads);
    writePng(out, W, H, toBytes(img));
    std::printf("wrote %s (%dx%d, %d samples per pixel, %d threads, %.2f s)\n", out.c_str(), W, H, SPP, threads, secondsSince(t0));

    if (mode == "furnace") {
        // Look only at pixels near the sphere's centre, well inside its edge.
        double sum = 0; int count = 0;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                if (std::hypot(x - W / 2.0, y - H / 2.0) < H * 0.15) { sum += img[std::size_t(y) * W + x].x; ++count; }
        double mean = sum / count, err = std::fabs(mean - 0.5);
        std::printf("furnace: sphere mean %.5f, expected 0.50000, error %.5f -> %s\n", mean, err, err < 0.005 ? "PASS" : "FAIL");
        return err < 0.005 ? 0 : 1;
    }
}
