// Feasibility prototype 02 (gate 3): how much does a bounding volume hierarchy (BVH) help?
// Throwaway code (see docs/build-plan.md, slice 0).
//
// Build and run inside Ubuntu (WSL2), from this folder:
//   g++ -std=c++23 -O2 -Wall -Wextra -o out/bvh main.cpp
//   ./out/bvh            # brute force vs BVH on a ~100,000-triangle mesh, then a full render
//
// The problem: to find what a ray hits, the simple way tests it against every triangle. With 100,000
// triangles that is 100,000 tests per ray, and a render fires millions of rays.
//
// The idea of a BVH: put the whole mesh in a box. Split the triangles into two halves, each in its
// own smaller box, and repeat until each box holds a handful of triangles. That makes a tree.
// A ray that misses a box can skip everything inside it, so most of the tree is never visited.
// Testing a ray against a box is cheap, and roughly log2(N) levels deep instead of N tests.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

// ---------- Maths (same as prototype 01) ----------
struct Vec3 {
    double x = 0, y = 0, z = 0;
    constexpr Vec3 operator+(Vec3 o) const { return {x + o.x, y + o.y, z + o.z}; }
    constexpr Vec3 operator-(Vec3 o) const { return {x - o.x, y - o.y, z - o.z}; }
    constexpr Vec3 operator*(double s) const { return {x * s, y * s, z * s}; }
    constexpr Vec3 operator*(Vec3 o) const { return {x * o.x, y * o.y, z * o.z}; }
    constexpr Vec3 &operator+=(Vec3 o) { x += o.x; y += o.y; z += o.z; return *this; }
    constexpr double operator[](int i) const { return i == 0 ? x : i == 1 ? y : z; }
};
constexpr double dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
constexpr Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline Vec3 normalize(Vec3 v) { return v * (1.0 / std::sqrt(dot(v, v))); }
inline Vec3 vmin(Vec3 a, Vec3 b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
inline Vec3 vmax(Vec3 a, Vec3 b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }

struct Ray { Vec3 origin, dir; };

struct Rng {
    std::uint64_t state;
    explicit Rng(std::uint64_t seed) : state(seed) { state = std::uint64_t(next() * 0x1.0p64); next(); }
    double next() {
        std::uint64_t z = (state += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return double((z ^ (z >> 31)) >> 11) * 0x1.0p-53;
    }
};

// ---------- Triangles ----------
struct Triangle { Vec3 a, b, c; };

// Möller–Trumbore: solves for the distance t along the ray and the position (u, v) inside the
// triangle in one go, without first computing the triangle's plane. Returns t, or -1 for a miss.
double intersect(const Triangle &tri, const Ray &r) {
    Vec3 e1 = tri.b - tri.a, e2 = tri.c - tri.a;
    Vec3 p = cross(r.dir, e2);
    double det = dot(e1, p);
    if (std::fabs(det) < 1e-12) return -1;        // ray parallel to the triangle
    double inv = 1 / det;
    Vec3 s = r.origin - tri.a;
    double u = dot(s, p) * inv;
    if (u < 0 || u > 1) return -1;
    Vec3 q = cross(s, e1);
    double v = dot(r.dir, q) * inv;
    if (v < 0 || u + v > 1) return -1;
    double t = dot(e2, q) * inv;
    return t > 1e-6 ? t : -1;
}

struct Hit { double t = 1e30; int tri = -1; };

// The simple way: test every triangle. Correct, and the reference the BVH must agree with.
Hit intersectBrute(const std::vector<Triangle> &tris, const Ray &r) {
    Hit h;
    for (int i = 0; i < int(tris.size()); ++i) {
        double t = intersect(tris[i], r);
        if (t > 0 && t < h.t) h = {t, i};
    }
    return h;
}

// ---------- The BVH ----------
struct Box { Vec3 lo{1e30, 1e30, 1e30}, hi{-1e30, -1e30, -1e30}; };

// Slab test: a box is the overlap of three pairs of parallel planes ("slabs"). Work out where the
// ray enters and leaves each slab; if the latest entry comes before the earliest exit, it hits.
// `invDir` is 1/dir, computed once per ray, because multiplying is much faster than dividing.
bool hitBox(const Box &b, const Ray &r, Vec3 invDir, double tMax) {
    double t0 = 0, t1 = tMax;
    for (int a = 0; a < 3; ++a) {
        double tn = (b.lo[a] - r.origin[a]) * invDir[a], tf = (b.hi[a] - r.origin[a]) * invDir[a];
        if (tn > tf) std::swap(tn, tf);
        t0 = std::max(t0, tn); t1 = std::min(t1, tf);
        if (t0 > t1) return false;
    }
    return true;
}

// The tree is stored as one flat array of nodes, not as separate heap objects linked by pointers.
// Why: nodes sit next to each other in memory, so walking the tree stays in the CPU cache, and the
// whole tree can later be copied to the GPU in one go (pointers would be meaningless there).
// A leaf has count > 0 and its triangles are tris[first .. first+count).
// An inner node has count == 0; its children are at nodes[first] and nodes[first+1].
struct Node { Box box; int first = 0, count = 0; };

struct Bvh {
    std::vector<Node> nodes;
    std::vector<Triangle> tris;    // reordered copy so each leaf's triangles are contiguous

    explicit Bvh(std::vector<Triangle> input) : tris(std::move(input)) {
        nodes.reserve(2 * tris.size());
        nodes.push_back({});
        build(0, 0, int(tris.size()));
    }

    static Vec3 centroid(const Triangle &t) { return (t.a + t.b + t.c) * (1.0 / 3); }

    void build(int nodeIdx, int begin, int end) {
        Box box, centres;
        for (int i = begin; i < end; ++i) {
            box.lo = vmin(box.lo, vmin(tris[i].a, vmin(tris[i].b, tris[i].c)));
            box.hi = vmax(box.hi, vmax(tris[i].a, vmax(tris[i].b, tris[i].c)));
            Vec3 c = centroid(tris[i]);
            centres.lo = vmin(centres.lo, c); centres.hi = vmax(centres.hi, c);
        }
        nodes[nodeIdx].box = box;
        if (end - begin <= 4) { nodes[nodeIdx].first = begin; nodes[nodeIdx].count = end - begin; return; }

        // Split along the longest axis at the median triangle. Simple and always balanced.
        // A better rule, the surface area heuristic (SAH), is planned for slice 4.
        Vec3 ext = centres.hi - centres.lo;
        int axis = ext.x > ext.y && ext.x > ext.z ? 0 : ext.y > ext.z ? 1 : 2;
        int mid = (begin + end) / 2;
        std::nth_element(tris.begin() + begin, tris.begin() + mid, tris.begin() + end,
                         [axis](const Triangle &p, const Triangle &q) { return centroid(p)[axis] < centroid(q)[axis]; });

        int left = int(nodes.size());
        nodes.push_back({}); nodes.push_back({});
        nodes[nodeIdx].first = left;   // note: push_back may move the array, so index, never hold a reference
        build(left, begin, mid);
        build(left + 1, mid, end);
    }

    Hit intersect(const Ray &r) const {
        Hit h;
        Vec3 inv{1 / r.dir.x, 1 / r.dir.y, 1 / r.dir.z};
        int stack[64], sp = 0;         // explicit stack instead of recursion: no function-call cost
        stack[sp++] = 0;
        while (sp) {
            const Node &n = nodes[stack[--sp]];
            if (!hitBox(n.box, r, inv, h.t)) continue;   // passing h.t skips boxes beyond the best hit so far
            if (n.count) {
                for (int i = n.first; i < n.first + n.count; ++i) {
                    double t = ::intersect(tris[i], r);
                    if (t > 0 && t < h.t) h = {t, i};
                }
            } else {
                stack[sp++] = n.first; stack[sp++] = n.first + 1;
            }
        }
        return h;
    }
};

// ---------- A generated test mesh ----------
// A bumpy torus (doughnut). Generating it in code avoids downloading a model and lets us pick the
// triangle count exactly: rings x segments x 2 triangles.
std::vector<Triangle> makeTorus(int rings, int segments) {
    auto point = [&](int i, int j) {
        double u = 2 * M_PI * i / rings, v = 2 * M_PI * j / segments;
        double r = 0.35 + 0.03 * std::sin(12 * u) * std::sin(6 * v);   // the bumps
        double R = 1.0;
        return Vec3{(R + r * std::cos(v)) * std::cos(u), r * std::sin(v), (R + r * std::cos(v)) * std::sin(u)};
    };
    std::vector<Triangle> tris;
    tris.reserve(std::size_t(rings) * segments * 2);
    for (int i = 0; i < rings; ++i)
        for (int j = 0; j < segments; ++j) {
            Vec3 p00 = point(i, j), p10 = point(i + 1, j), p01 = point(i, j + 1), p11 = point(i + 1, j + 1);
            tris.push_back({p00, p10, p11});
            tris.push_back({p00, p11, p01});
        }
    return tris;
}

// ---------- Camera, output, threading (as in prototype 01) ----------
Ray cameraRay(double px, double py, int W, int H) {
    Vec3 eye{0, 1.6, 2.6}, target{0, -0.1, 0};
    Vec3 fwd = normalize(target - eye), right = normalize(cross(fwd, {0, 1, 0})), up = cross(right, fwd);
    double viewH = 0.9, viewW = viewH * W / H;
    double u = px / W - 0.5, v = 0.5 - py / H;
    return {eye, normalize(fwd + right * (u * viewW) + up * (v * viewH))};
}

template <class Fn> void parallelRows(int H, Fn rowFn) {
    std::atomic<int> next{0};
    auto worker = [&] { for (int y; (y = next.fetch_add(1)) < H;) rowFn(y); };
    std::vector<std::jthread> pool;
    for (unsigned t = 1; t < std::thread::hardware_concurrency(); ++t) pool.emplace_back(worker);
    worker();
}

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
std::uint8_t toByte(double v) { v = std::pow(std::clamp(v, 0.0, 1.0), 1 / 2.2); return std::uint8_t(v * 255 + 0.5); }

double secondsSince(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

// ---------- Main: the gate 3 experiment ----------
int main() {
    auto mesh = makeTorus(400, 130);   // 400 x 130 x 2 = 104,000 triangles
    std::printf("mesh: %zu triangles\n", mesh.size());

    auto t0 = std::chrono::steady_clock::now();
    Bvh bvh(mesh);
    std::printf("BVH build: %.3f s, %zu nodes\n", secondsSince(t0), bvh.nodes.size());

    // Step 1: one ray per pixel through both methods. They must hit the same surface everywhere.
    // We compare the distance t, not the triangle number, because the BVH reorders its triangles.
    const int W = 320, H = 180;
    std::vector<double> tBrute(W * H), tBvh(W * H);

    t0 = std::chrono::steady_clock::now();
    parallelRows(H, [&](int y) { for (int x = 0; x < W; ++x) tBrute[y * W + x] = intersectBrute(mesh, cameraRay(x + 0.5, y + 0.5, W, H)).t; });
    double secsBrute = secondsSince(t0);

    t0 = std::chrono::steady_clock::now();
    parallelRows(H, [&](int y) { for (int x = 0; x < W; ++x) tBvh[y * W + x] = bvh.intersect(cameraRay(x + 0.5, y + 0.5, W, H)).t; });
    double secsBvh = secondsSince(t0);

    int mismatches = 0, hits = 0;
    for (int i = 0; i < W * H; ++i) {
        if (tBrute[i] < 1e29) ++hits;
        if (std::fabs(tBrute[i] - tBvh[i]) > 1e-9) ++mismatches;
    }
    double rays = double(W) * H;
    std::printf("\n%d x %d camera rays (%d hit the mesh), all CPU threads:\n", W, H, hits);
    std::printf("  brute force  %8.3f s   %12.0f rays/s\n", secsBrute, rays / secsBrute);
    std::printf("  BVH          %8.3f s   %12.0f rays/s\n", secsBvh, rays / secsBvh);
    std::printf("  speed-up     %8.0fx\n", secsBrute / secsBvh);
    std::printf("  agreement    %s (%d of %d pixels differ)\n", mismatches == 0 ? "PASS" : "FAIL", mismatches, W * H);

    // Step 2: a real path-traced render with the BVH, to show it is now practical.
    const int RW = 640, RH = 360, SPP = 32;
    std::vector<std::uint8_t> rgb(std::size_t(RW) * RH * 3);
    t0 = std::chrono::steady_clock::now();
    parallelRows(RH, [&](int y) {
        for (int x = 0; x < RW; ++x) {
            Rng rng(std::uint64_t(y) * RW + x);
            Vec3 sum{};
            for (int s = 0; s < SPP; ++s) {
                Ray r = cameraRay(x + rng.next(), y + rng.next(), RW, RH);
                Vec3 throughput{1, 1, 1}, colour{};
                for (int depth = 0; depth < 8; ++depth) {
                    Hit h = bvh.intersect(r);
                    if (h.tri < 0) {               // escaped: sky light, brighter from above
                        double t = 0.5 * (r.dir.y + 1);
                        colour = throughput * (Vec3{1, 1, 1} * (1 - t) + Vec3{0.6, 0.75, 1.0} * t);
                        break;
                    }
                    const Triangle &tri = bvh.tris[h.tri];
                    Vec3 n = normalize(cross(tri.b - tri.a, tri.c - tri.a));
                    if (dot(n, r.dir) > 0) n = n * -1.0;   // face the normal towards the ray
                    throughput = throughput * Vec3{0.85, 0.55, 0.3};   // copper-coloured diffuse
                    double u1 = rng.next(), u2 = rng.next(), rr = std::sqrt(u1), phi = 2 * M_PI * u2;
                    Vec3 a = std::fabs(n.x) > 0.9 ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
                    Vec3 t = normalize(cross(a, n)), bt = cross(n, t);
                    r = {r.origin + r.dir * h.t + n * 1e-6,
                         normalize(t * (rr * std::cos(phi)) + bt * (rr * std::sin(phi)) + n * std::sqrt(1 - u1))};
                }
                sum += colour;
            }
            Vec3 c = sum * (1.0 / SPP);
            std::size_t i = (std::size_t(y) * RW + x) * 3;
            rgb[i] = toByte(c.x); rgb[i + 1] = toByte(c.y); rgb[i + 2] = toByte(c.z);
        }
    });
    double secsRender = secondsSince(t0);
    writePng("out/torus.png", RW, RH, rgb);
    std::printf("\nrender: out/torus.png, %d x %d, %d samples per pixel, %.2f s with the BVH\n", RW, RH, SPP, secsRender);
    std::printf("estimated time with brute force: about %.0f minutes\n", secsRender * (secsBrute / secsBvh) / 60);
    return mismatches == 0 ? 0 : 1;
}
