// Arena I set dressing after the reference (references/arena 1 reference image.jpeg): broken
// flagstones and puddles, a stony bank sinking into Inkin, mooring posts, and ground and ruins
// that run on into the mist so the arena never reads as a floating island.
// Authored in v1 units like arena_greybox.cpp (scaled with the rest of the arena).
#include "arena_dressing.hpp"

#include "arena_greybox.hpp"
#include "procgen.hpp"

#include <glm/gtc/matrix_inverse.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace nine {
namespace {

using procgen::hash01;
using procgen::range;

constexpr float kPi = 3.14159265f;
constexpr float kIslandRx = kIslandRadiusX;
constexpr float kIslandRz = kIslandRadiusZ;

[[nodiscard]] float smooth(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/// Smooth, deterministic 0..1 noise from a few sines (enough for terrain and stain patches).
[[nodiscard]] float wave(float x, float z, float seed) {
    const float n = 0.5f * std::sin(0.21f * x + 1.3f + seed) * std::sin(0.17f * z + 0.4f + seed * 0.7f) +
                    0.3f * std::sin(0.53f * x - 0.41f * z + 2.0f + seed * 1.3f) +
                    0.2f * std::sin(1.1f * x + 0.9f * z + seed * 2.1f);
    return 0.5f + 0.5f * n;
}

/// Distance outside the island's (approximate) ellipse along the ray from its centre.
[[nodiscard]] float outsideDistance(const nu::Vec2& p, const IslandShape& island) {
    const nu::Vec2 d = p - island.center;
    const float len = glm::length(d);
    if (len < 1.0e-4f) {
        return -kIslandRx;
    }
    const nu::Vec2 dir = d / len;
    const float edge = 1.0f / std::sqrt((dir.x * dir.x) / (kIslandRx * kIslandRx) +
                                        (dir.y * dir.y) / (kIslandRz * kIslandRz));
    return len - edge;
}

/// Outskirts height at distance `d` beyond the island edge, in direction `dir` from its centre.
[[nodiscard]] float outskirtsHeight(const nu::Vec2& p, const nu::Vec2& dir, float d) {
    const float south = smooth(0.05f, 0.5f, dir.y);   // toward Inkin
    const float north = smooth(0.55f, 0.85f, -dir.y); // behind the wall: the cliff of the ink fall
    const float n = wave(p.x, p.y, 0.0f);
    const float land = 0.22f * smooth(0.0f, 1.2f, d) + 1.6f * smooth(2.0f, 26.0f, d) * (0.35f + 0.65f * n) +
                       0.35f * (wave(p.x * 2.3f, p.y * 2.3f, 4.0f) - 0.5f) * smooth(0.5f, 3.0f, d) + 0.018f * d;
    const float bank = -0.65f * smooth(0.0f, 2.5f, d) - 0.9f * smooth(2.0f, 12.0f, d) - 0.01f * d;
    const float cliff = -0.3f - 9.0f * smooth(1.0f, 7.0f, d); // under the path floor, not through it
    float h = land + (bank - land) * south;
    return h + (cliff - h) * north;
}

void prism(MeshBuilder& out, const nu::Vec3& base, float radius, float height, int sides, const nu::Vec3& color,
           float lean = 0.0f, float leanYaw = 0.0f) {
    const nu::Mat4 m = glm::translate(nu::Mat4{1.0f}, base) *
                       glm::rotate(nu::Mat4{1.0f}, leanYaw, nu::Vec3{0.0f, 1.0f, 0.0f}) *
                       glm::rotate(nu::Mat4{1.0f}, lean, nu::Vec3{1.0f, 0.0f, 0.0f});
    for (int s = 0; s < sides; ++s) {
        const float a0 = 2.0f * kPi * static_cast<float>(s) / static_cast<float>(sides);
        const float a1 = 2.0f * kPi * static_cast<float>(s + 1) / static_cast<float>(sides);
        const nu::Vec3 p0{std::cos(a0) * radius, 0.0f, std::sin(a0) * radius};
        const nu::Vec3 p1{std::cos(a1) * radius, 0.0f, std::sin(a1) * radius};
        const auto w = [&](const nu::Vec3& p) { return nu::Vec3{m * nu::Vec4{p, 1.0f}}; };
        out.quad(w(p1), w(p0), w(p0 + nu::Vec3{0.0f, height, 0.0f}), w(p1 + nu::Vec3{0.0f, height, 0.0f}), color);
    }
    // Top cap (fan as quads of a centre).
    const nu::Vec3 top = nu::Vec3{m * nu::Vec4{0.0f, height, 0.0f, 1.0f}};
    for (int s = 0; s < sides; ++s) {
        const float a0 = 2.0f * kPi * static_cast<float>(s) / static_cast<float>(sides);
        const float a1 = 2.0f * kPi * static_cast<float>(s + 1) / static_cast<float>(sides);
        const nu::Vec3 p0 = nu::Vec3{m * nu::Vec4{std::cos(a0) * radius, height, std::sin(a0) * radius, 1.0f}};
        const nu::Vec3 p1 = nu::Vec3{m * nu::Vec4{std::cos(a1) * radius, height, std::sin(a1) * radius, 1.0f}};
        out.quad(top, p1, p0, top, color);
    }
}

} // namespace

// ---------------------------------------------------------------------------------------------

void MeshBuilder::box(const nu::Mat4& m, const nu::Vec3& color) {
    const nu::Mat3 nm = glm::inverseTranspose(nu::Mat3{m});
    const auto face = [&](nu::Vec3 n, nu::Vec3 a, nu::Vec3 b, nu::Vec3 c, nu::Vec3 d) {
        const nu::Vec3 wn = glm::normalize(nm * n);
        const uint32_t base = static_cast<uint32_t>(verts.size());
        for (const nu::Vec3& p : {a, b, c, d}) {
            nu::Vertex v{};
            v.position = nu::Vec3{m * nu::Vec4{p, 1.0f}};
            v.normal = wn;
            v.color = {color, 1.0f};
            verts.push_back(v);
        }
        indices.insert(indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    };
    constexpr float h = 0.5f;
    face({0, 0, 1}, {-h, -h, h}, {h, -h, h}, {h, h, h}, {-h, h, h});
    face({0, 0, -1}, {h, -h, -h}, {-h, -h, -h}, {-h, h, -h}, {h, h, -h});
    face({0, 1, 0}, {-h, h, h}, {h, h, h}, {h, h, -h}, {-h, h, -h});
    face({0, -1, 0}, {-h, -h, -h}, {h, -h, -h}, {h, -h, h}, {-h, -h, h});
    face({1, 0, 0}, {h, -h, h}, {h, -h, -h}, {h, h, -h}, {h, h, h});
    face({-1, 0, 0}, {-h, -h, -h}, {-h, -h, h}, {-h, h, h}, {-h, h, -h});
}

void MeshBuilder::quad(const nu::Vec3& a, const nu::Vec3& b, const nu::Vec3& c, const nu::Vec3& d,
                       const nu::Vec3& color) {
    nu::Vec3 n = glm::cross(b - a, c - a);
    if (glm::dot(n, n) < 1.0e-12f) {
        n = glm::cross(c - a, d - a);
    }
    n = glm::dot(n, n) > 1.0e-12f ? glm::normalize(n) : nu::Vec3{0.0f, 1.0f, 0.0f};
    const uint32_t base = static_cast<uint32_t>(verts.size());
    for (const nu::Vec3& p : {a, b, c, d}) {
        nu::Vertex v{};
        v.position = p;
        v.normal = n;
        v.color = {color, 1.0f};
        verts.push_back(v);
    }
    indices.insert(indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
}

nu::GpuMesh createFlutedColumn(nu::MeshFactory& factory, int flutes) {
    // Each flute is a shallow concave channel between sharp arrises.
    const int perFlute = 6;
    const int n = flutes * perFlute;
    const auto radiusAt = [&](float a) {
        const float t = std::fmod(a * static_cast<float>(flutes) / (2.0f * kPi), 1.0f); // 0..1 across a flute
        return 0.5f - 0.04f * std::sin(t * kPi);
    };
    std::vector<nu::Vertex> v;
    std::vector<uint32_t> idx;
    const nu::Vec4 col{0.65f, 0.66f, 0.7f, 1.0f}; // same base tint as MeshFactory::createCube
    for (int i = 0; i <= n; ++i) {
        const float a = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(n);
        const float r = radiusAt(a);
        const float da = 1.0e-3f;
        const nu::Vec2 p{std::cos(a) * r, std::sin(a) * r};
        const nu::Vec2 q{std::cos(a + da) * radiusAt(a + da), std::sin(a + da) * radiusAt(a + da)};
        const nu::Vec2 tangent = glm::normalize(q - p);
        const nu::Vec3 normal{tangent.y, 0.0f, -tangent.x};
        for (float y : {-0.5f, 0.5f}) {
            nu::Vertex vert{};
            vert.position = {p.x, y, p.y};
            vert.normal = normal;
            vert.uv = {static_cast<float>(i) / static_cast<float>(n), y + 0.5f};
            vert.color = col;
            v.push_back(vert);
        }
    }
    for (int i = 0; i < n; ++i) {
        const uint32_t a = static_cast<uint32_t>(i * 2);
        idx.insert(idx.end(), {a, a + 1, a + 3, a, a + 3, a + 2});
    }
    for (float y : {-0.5f, 0.5f}) { // caps
        const uint32_t centre = static_cast<uint32_t>(v.size());
        nu::Vertex c{};
        c.position = {0.0f, y, 0.0f};
        c.normal = {0.0f, y > 0.0f ? 1.0f : -1.0f, 0.0f};
        c.color = col;
        v.push_back(c);
        const uint32_t ring = static_cast<uint32_t>(v.size());
        for (int i = 0; i <= n; ++i) {
            const float a = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(n);
            nu::Vertex r = c;
            r.position = {std::cos(a) * radiusAt(a), y, std::sin(a) * radiusAt(a)};
            v.push_back(r);
        }
        for (int i = 0; i < n; ++i) {
            const uint32_t a = ring + static_cast<uint32_t>(i);
            if (y > 0.0f) {
                idx.insert(idx.end(), {centre, a + 1, a});
            } else {
                idx.insert(idx.end(), {centre, a, a + 1});
            }
        }
    }
    return factory.create(v, idx);
}

void buildOutskirts(MeshBuilder& out, const IslandShape& island) {
    constexpr float kRings[] = {0.0f, 0.7f, 1.8f, 3.5f, 6.0f, 10.0f, 16.0f, 25.0f, 38.0f, 55.0f, 80.0f};
    constexpr int kRingCount = static_cast<int>(std::size(kRings));
    const int n = static_cast<int>(island.outline.size());
    const uint32_t base = static_cast<uint32_t>(out.verts.size());
    for (int r = 0; r < kRingCount; ++r) {
        for (int i = 0; i < n; ++i) {
            const nu::Vec2 o = island.outline[static_cast<size_t>(i)];
            nu::Vec2 dir = o - island.center;
            dir = glm::length(dir) > 1.0e-4f ? glm::normalize(dir) : nu::Vec2{0.0f, 1.0f};
            const float d = kRings[r];
            const nu::Vec2 p = o + dir * d;
            const float h = r == 0 ? 0.0f : outskirtsHeight(p, dir, d);
            nu::Vertex v{};
            v.position = {p.x, h, p.y};
            v.normal = {0.0f, 1.0f, 0.0f};
            const float n0 = wave(p.x * 1.7f, p.y * 1.7f, 9.0f);
            const float tone = 0.07f + 0.05f * n0;
            const float wet = smooth(0.1f, -0.4f, h); // darker where Inkin has soaked it
            v.color = {nu::Vec3{tone, tone * 1.01f, tone * 1.04f} * (1.0f - 0.55f * wet), 1.0f};
            out.verts.push_back(v);
        }
    }
    const auto at = [&](int r, int i) { return base + static_cast<uint32_t>(r * n + (i + n) % n); };
    for (int r = 0; r + 1 < kRingCount; ++r) {
        for (int i = 0; i < n; ++i) {
            // Wound so the faces look up (the outline runs counter-clockwise seen from +Y).
            out.indices.insert(out.indices.end(), {at(r, i), at(r + 1, i + 1), at(r + 1, i), at(r, i), at(r, i + 1),
                                                   at(r + 1, i + 1)});
        }
    }
    // Smooth normals from the faces (and fix winding if the outline runs the other way).
    std::vector<nu::Vec3> acc(out.verts.size() - base, nu::Vec3{0.0f});
    for (size_t k = 0; k + 2 < out.indices.size(); k += 3) {
        const uint32_t a = out.indices[k];
        if (a < base) {
            continue;
        }
        const nu::Vec3 fn = glm::cross(out.verts[out.indices[k + 1]].position - out.verts[a].position,
                                       out.verts[out.indices[k + 2]].position - out.verts[a].position);
        for (int c = 0; c < 3; ++c) {
            acc[out.indices[k + static_cast<size_t>(c)] - base] += fn;
        }
    }
    float up = 0.0f;
    for (const nu::Vec3& a : acc) {
        up += a.y;
    }
    const float flip = up < 0.0f ? -1.0f : 1.0f;
    if (flip < 0.0f) {
        for (size_t k = 0; k + 2 < out.indices.size(); k += 3) {
            if (out.indices[k] >= base) {
                std::swap(out.indices[k + 1], out.indices[k + 2]);
            }
        }
    }
    for (size_t k = 0; k < acc.size(); ++k) {
        const nu::Vec3 nrm = acc[k] * flip;
        out.verts[base + k].normal = glm::dot(nrm, nrm) > 1.0e-10f ? glm::normalize(nrm) : nu::Vec3{0.0f, 1.0f, 0.0f};
    }
}

void buildPaving(MeshBuilder& out, const IslandShape& island, nu::Vec2 landing, bool withLanding,
                 const GroundQuery& ground) {
    constexpr float kGap = 0.07f;
    // The spawn landing: one big level slab with a clear margin of whole slabs around it. It has
    // its own collider (buildArenaOneGreybox), so he stands on it, not in it. Its top is above
    // the puddle film, so no puddle shows through it.
    constexpr nu::Vec2 kLandingHalf = kSpawnLandingHalf;
    constexpr nu::Vec2 kLandingClear{1.9f, 1.7f};
    const auto inLandingClear = [&](nu::Vec2 c, nu::Vec2 half) {
        return std::abs(c.x - landing.x) < kLandingClear.x + half.x && std::abs(c.y - landing.y) < kLandingClear.y + half.y;
    };
    withLanding = withLanding && island.walkable(landing, 0.0f, false);
    if (withLanding) {
        const float y = ground.height(landing);
        const nu::Mat4 m = glm::translate(nu::Mat4{1.0f}, nu::Vec3{landing.x, y + kSpawnLandingTop - 0.08f, landing.y}) *
                           glm::scale(nu::Mat4{1.0f}, nu::Vec3{kLandingHalf.x * 2.0f, 0.16f, kLandingHalf.y * 2.0f});
        out.box(m, nu::Vec3{0.15f, 0.155f, 0.16f});
    }
    int row = 0;
    for (float z = island.wallZ + 0.6f; z < island.center.y + kIslandRz; ++row) {
        const float depth = range(row, 101, 0.75f, 1.3f);
        float x = -kIslandRx - range(row, 102, 0.0f, 1.0f);
        int col = 0;
        while (x < kIslandRx) {
            const int id = row * 211 + col;
            const float width = range(id, 103, 0.8f, 1.7f);
            const nu::Vec2 c{x + width * 0.5f, z + depth * 0.5f};
            x += width;
            ++col;
            if (!island.walkable(c, 0.9f, false)) {
                continue;
            }
            const nu::Vec2 half{width * 0.5f, depth * 0.5f};
            if (withLanding && std::abs(c.x - landing.x) < kLandingHalf.x + half.x &&
                std::abs(c.y - landing.y) < kLandingHalf.y + half.y) {
                continue; // under the landing slab
            }
            if (ground.keepClear(c, std::max(half.x, half.y))) {
                continue; // under a terrace / ramp, or on a basin rim
            }
            const bool nearLanding = withLanding && inLandingClear(c, half);
            const float mud = nearLanding ? 0.0f : wave(c.x * 0.9f, c.y * 0.9f, 3.0f);
            if (!nearLanding && (mud > 0.68f || hash01(id, 104) < 0.05f)) {
                continue; // broken paving: mud shows through
            }
            // Waterlogged hollows: slabs sink below the puddle film so the water reads on top.
            // Tops stay low (the walking surface is y = 0) so feet don't visibly sink into them, but
            // high enough that the slab edges still read.
            const float sunk = smooth(0.42f, 0.5f, mud);
            const float top = ground.height(c) + 0.012f + range(id, 105, 0.0f, 0.02f) - 0.045f * sunk;
            const nu::Mat4 m = glm::translate(nu::Mat4{1.0f}, nu::Vec3{c.x, top - 0.08f, c.y}) *
                               glm::rotate(nu::Mat4{1.0f}, range(id, 106, -0.04f, 0.04f), nu::Vec3{0, 1, 0}) *
                               glm::rotate(nu::Mat4{1.0f}, range(id, 107, -0.035f, 0.035f), nu::Vec3{1, 0, 0}) *
                               glm::rotate(nu::Mat4{1.0f}, range(id, 108, -0.035f, 0.035f), nu::Vec3{0, 0, 1}) *
                               glm::scale(nu::Mat4{1.0f}, nu::Vec3{width - kGap, 0.16f, depth - kGap});
            float tone = range(id, 109, 0.12f, 0.19f);
            if (hash01(id, 110) < 0.2f) {
                tone *= 0.72f; // stained slab
            }
            const float shore = smooth(island.center.y + 0.5f * kIslandRz, island.center.y + 0.95f * kIslandRz, c.y);
            const float sunken = smooth(-0.1f, -1.0f, ground.height(c)); // basin floors: ink-stained
            tone *= (1.0f - 0.25f * shore - 0.2f * smooth(0.5f, 0.68f, mud)) * (1.0f - 0.35f * sunken); // wetter near the shore
            out.box(m, nu::Vec3{tone * 0.96f, tone * 0.99f, tone});
        }
        z += depth;
    }
}

void buildPuddles(MeshBuilder& out, const IslandShape& island, const GroundQuery& ground) {
    int placed = 0;
    for (int k = 0; k < 400 && placed < 44; ++k) {
        const nu::Vec2 p{range(k, 121, -kIslandRx * 0.86f, kIslandRx * 0.86f),
                         range(k, 122, island.wallZ + 2.0f, island.center.y + kIslandRz * 0.9f)};
        if (!island.walkable(p, 1.5f, false) || wave(p.x * 0.9f, p.y * 0.9f, 3.0f) < 0.45f) {
            continue;
        }
        const float rx = range(k, 123, 0.5f, 1.7f);
        if (ground.keepClear(p, rx * 1.2f)) {
            continue;
        }
        ++placed;
        const float rz = rx * range(k, 124, 0.45f, 0.9f);
        const float yaw = range(k, 125, 0.0f, kPi);
        constexpr int kSides = 12;
        const nu::Vec3 centre{p.x, ground.height(p) + 0.024f, p.y}; // over the sunken slabs, under the landing slab
        for (int s = 0; s < kSides; ++s) {
            const auto rim = [&](int i) {
                const float a = 2.0f * kPi * static_cast<float>(i) / kSides;
                const float wob = 1.0f + 0.18f * std::sin(a * 3.0f + static_cast<float>(k));
                const float lx = std::cos(a) * rx * wob;
                const float lz = std::sin(a) * rz * wob;
                return centre + nu::Vec3{lx * std::cos(yaw) - lz * std::sin(yaw), 0.0f, lx * std::sin(yaw) + lz * std::cos(yaw)};
            };
            out.quad(centre, rim(s + 1), rim(s), centre, nu::Vec3{0.03f, 0.035f, 0.042f});
        }
    }
}

void buildShore(MeshBuilder& stone, MeshBuilder& wood, const IslandShape& island) {
    const auto edgeZ = [&](float x) {
        const float t = std::clamp(x / kIslandRx, -0.98f, 0.98f);
        return island.center.y + kIslandRz * std::sqrt(1.0f - t * t);
    };
    // Steps down into Inkin below the spawn, cracked and partly gone.
    const float top = edgeZ(0.0f) - 1.2f;
    for (int k = 0; k < 8; ++k) {
        const float z = top + static_cast<float>(k) * 0.62f;
        const float y = -0.17f * static_cast<float>(k);
        for (int b = -2; b <= 2; ++b) {
            const int id = k * 7 + b + 50;
            if (k > 1 && hash01(id, 131) < 0.22f) {
                continue;
            }
            const float w = 1.25f;
            const nu::Mat4 m = glm::translate(nu::Mat4{1.0f}, nu::Vec3{static_cast<float>(b) * w + range(id, 132, -0.05f, 0.05f),
                                                                       y - 0.6f, z + 0.31f}) *
                               glm::rotate(nu::Mat4{1.0f}, range(id, 133, -0.05f, 0.05f), nu::Vec3{0, 1, 0}) *
                               glm::rotate(nu::Mat4{1.0f}, range(id, 134, -0.04f, 0.06f), nu::Vec3{1, 0, 0}) *
                               glm::scale(nu::Mat4{1.0f}, nu::Vec3{w - 0.06f, 1.2f, 0.66f});
            const float tone = range(id, 135, 0.16f, 0.22f) * (1.0f - 0.08f * static_cast<float>(k));
            stone.box(m, nu::Vec3{tone * 0.96f, tone, tone * 1.02f});
        }
    }
    // A collapsed slab pier, west of the steps, sliding under the ink.
    for (int k = 0; k < 5; ++k) {
        const float x = -9.0f + range(k, 141, -0.3f, 0.3f);
        const float z = edgeZ(-9.0f) - 0.6f + static_cast<float>(k) * 2.1f;
        const nu::Mat4 m = glm::translate(nu::Mat4{1.0f}, nu::Vec3{x, -0.12f - 0.16f * static_cast<float>(k), z}) *
                           glm::rotate(nu::Mat4{1.0f}, range(k, 142, -0.25f, 0.25f), nu::Vec3{0, 1, 0}) *
                           glm::rotate(nu::Mat4{1.0f}, range(k, 143, 0.04f, 0.16f), nu::Vec3{1, 0, 0}) *
                           glm::rotate(nu::Mat4{1.0f}, range(k, 144, -0.12f, 0.12f), nu::Vec3{0, 0, 1}) *
                           glm::scale(nu::Mat4{1.0f}, nu::Vec3{1.6f, 0.3f, 2.0f});
        const float tone = range(k, 145, 0.15f, 0.2f);
        stone.box(m, nu::Vec3{tone * 0.96f, tone, tone * 1.02f});
    }
    // Mooring posts: the Ferryman's landing, rotting in the water.
    for (int k = 0; k < 15; ++k) {
        const float x = range(k, 151, -kIslandRx * 0.65f, kIslandRx * 0.65f);
        const float z = edgeZ(x) + range(k, 152, 1.2f, 9.0f);
        const float h = range(k, 153, 1.4f, 2.8f);
        const nu::Vec3 brown{0.055f, 0.042f, 0.034f};
        prism(wood, {x, -1.5f, z}, range(k, 154, 0.09f, 0.14f), h + 1.5f, 7, brown * range(k, 155, 0.8f, 1.2f),
              range(k, 156, -0.28f, 0.28f), range(k, 157, 0.0f, kPi));
    }
}

void buildDistantRuins(MeshBuilder& out, const IslandShape& island) {
    // Column groups and lone shafts standing in the mist, east and west (and a little south),
    // like the colonnades fading out at the reference's far left.
    for (int g = 0; g < 9; ++g) {
        const float side = g % 2 == 0 ? -1.0f : 1.0f;
        const float a = range(g, 161, -0.55f, 0.75f);
        const float dist = range(g, 162, kIslandRx + 10.0f, kIslandRx + 32.0f);
        const nu::Vec2 dir{side * std::cos(a), std::sin(a)};
        const nu::Vec2 c = island.center + dir * dist;
        const float ground = outskirtsHeight(c, glm::normalize(dir), outsideDistance(c, island));
        const int columns = 2 + static_cast<int>(hash01(g, 163) * 3.0f);
        const float yaw = range(g, 164, 0.0f, kPi);
        const nu::Vec2 along{std::cos(yaw), std::sin(yaw)};
        std::array<float, 4> heights{};
        for (int k = 0; k < columns; ++k) {
            const int id = g * 13 + k;
            const nu::Vec2 p = c + along * (static_cast<float>(k) * 3.4f);
            const float h = hash01(id, 165) < 0.3f ? range(id, 166, 1.5f, 3.0f) : range(id, 167, 5.0f, 7.0f);
            heights[static_cast<size_t>(k)] = h;
            const float tone = range(id, 168, 0.16f, 0.24f);
            prism(out, {p.x, ground - 0.6f, p.y}, 0.48f, h + 0.6f, 10, nu::Vec3{tone * 0.97f, tone, tone * 1.02f});
        }
        // Entablature over the first pair, only where both columns still stand full height.
        const float carry = std::min(heights[0], heights[1]);
        if (hash01(g, 169) < 0.5f && columns >= 2 && carry >= 5.0f) {
            const nu::Vec2 mid = c + along * 1.7f;
            const nu::Mat4 m = glm::translate(nu::Mat4{1.0f}, nu::Vec3{mid.x, ground + carry + 0.45f, mid.y}) *
                               glm::rotate(nu::Mat4{1.0f}, -yaw, nu::Vec3{0, 1, 0}) *
                               glm::scale(nu::Mat4{1.0f}, nu::Vec3{4.6f, 0.9f, 1.2f});
            out.box(m, nu::Vec3{0.2f, 0.205f, 0.21f});
        }
    }
}

void buildGate(MeshBuilder& out, const nu::Vec3& h) {
    const nu::Vec3 iron{0.045f, 0.042f, 0.04f};
    const auto at = [](const nu::Vec3& p, const nu::Vec3& size) {
        return glm::translate(nu::Mat4{1.0f}, p) * glm::scale(nu::Mat4{1.0f}, size);
    };
    // Planks: two leaves with a dark seam between them.
    constexpr int kPlanksPerLeaf = 5;
    const float leafWidth = h.x - 0.03f;
    const float plank = leafWidth / static_cast<float>(kPlanksPerLeaf);
    for (int leaf = 0; leaf < 2; ++leaf) {
        const float x0 = leaf == 0 ? -h.x : 0.03f;
        for (int k = 0; k < kPlanksPerLeaf; ++k) {
            const int id = leaf * 17 + k;
            const float tone = range(id, 181, 0.09f, 0.14f);
            const float drop = range(id, 182, 0.0f, 0.12f); // uneven, rotted plank ends
            const float x = x0 + (static_cast<float>(k) + 0.5f) * plank;
            out.box(at({x, -drop * 0.5f, range(id, 183, -0.02f, 0.02f)}, {plank - 0.025f, h.y * 2.0f - drop, h.z * 1.6f}),
                    {tone * 1.05f, tone * 0.82f, tone * 0.6f});
        }
    }
    out.box(at({0.0f, 0.0f, 0.0f}, {0.08f, h.y * 2.0f, h.z * 1.2f}), iron * 0.6f); // seam
    // Iron straps across both faces, studded.
    for (const float v : {-0.72f, -0.05f, 0.62f}) {
        const float y = v * h.y;
        for (const float face : {-1.0f, 1.0f}) {
            const float z = face * (h.z * 0.8f + 0.03f);
            out.box(at({0.0f, y, z}, {h.x * 2.0f - 0.12f, 0.2f, 0.06f}), iron);
            for (float x = -h.x + 0.25f; x < h.x - 0.2f; x += 0.38f) {
                out.box(at({x, y, z + face * 0.04f}, {0.09f, 0.09f, 0.06f}), iron * 1.4f);
            }
        }
    }
    // Ring pulls on the vale-facing side of each leaf.
    for (const float side : {-1.0f, 1.0f}) {
        out.box(at({side * 0.45f, -0.25f * h.y, h.z * 0.8f + 0.1f}, {0.06f, 0.42f, 0.06f}), iron * 1.2f);
    }
}

} // namespace nine
