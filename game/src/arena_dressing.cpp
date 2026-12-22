// Arena I set dressing after the reference (references/arena 1 reference image.jpeg): broken
// flagstones and puddles, a stony bank sinking into Inkin, mooring posts, and ground and ruins
// that run on into the mist so the arena never reads as a floating island.
// Authored in v1 units like arena_greybox.cpp (scaled with the rest of the arena).
#include "arena_dressing.hpp"

#include "arena_greybox.hpp"
#include "map_data.hpp"
#include "procgen.hpp"

#include <glm/gtc/matrix_inverse.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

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

} // namespace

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
            const float tone = 0.7f + 0.5f * n0;
            const float wet = smooth(0.1f, -0.4f, h); // darker where Inkin has soaked it
            v.color = {nu::Vec3{tone, tone * 0.99f, tone * 0.97f} * (1.0f - 0.35f * wet), 1.0f - 0.55f * wet};
            v.uv = p * (out.unit / out.tile);
            v.tangent = {1.0f, 0.0f, 0.0f, 1.0f};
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

float groundWetness(nu::Vec2 p, const IslandShape& island) {
    const float mud = wave(p.x * 0.9f, p.y * 0.9f, 3.0f);
    const float shore = smooth(island.center.y + 0.72f * kIslandRz, island.center.y + 1.0f * kIslandRz, p.y);
    return std::clamp(smooth(0.60f, 0.84f, mud) + 0.35f * shore, 0.0f, 0.93f);
}

namespace {

/// Keeps the part of a convex polygon where dot(p, n) <= d.
void clipPolygon(std::vector<nu::Vec2>& poly, nu::Vec2 n, float d) {
    std::vector<nu::Vec2> out;
    out.reserve(poly.size() + 1);
    for (size_t i = 0; i < poly.size(); ++i) {
        const nu::Vec2 a = poly[i];
        const nu::Vec2 b = poly[(i + 1) % poly.size()];
        const float da = glm::dot(a, n) - d;
        const float db = glm::dot(b, n) - d;
        if (da <= 0.0f) {
            out.push_back(a);
        }
        if ((da < 0.0f) != (db < 0.0f)) {
            out.push_back(a + (b - a) * (da / (da - db)));
        }
    }
    poly = std::move(out);
}

[[nodiscard]] nu::Mat4 placed(const nu::Vec3& at, float yaw, const nu::Vec3& scale, float pitch = 0.0f, float roll = 0.0f) {
    return glm::translate(nu::Mat4{1.0f}, at) * glm::rotate(nu::Mat4{1.0f}, yaw, nu::Vec3{0, 1, 0}) *
           glm::rotate(nu::Mat4{1.0f}, pitch, nu::Vec3{1, 0, 0}) * glm::rotate(nu::Mat4{1.0f}, roll, nu::Vec3{0, 0, 1}) *
           glm::scale(nu::Mat4{1.0f}, scale);
}

/// Merges a kit piece given its size in metres (the builders are in v1 units).
void rockAt(SceneBuilder& out, const EnvArt& art, const char* kind, int kinds, int seed, const nu::Vec3& at, float metres,
            const nu::Vec3& tint, float wet = 0.0f, float flat = 1.0f) {
    const std::string name = std::string(kind) + "_" + std::to_string(static_cast<int>(hash01(seed, 301) * 0.999f * static_cast<float>(kinds)));
    const float s = metres / kArenaScaleV2;
    art.merge(name, placed(at, range(seed, 302, 0.0f, 2.0f * kPi), nu::Vec3{s, s * flat, s}, range(seed, 303, -0.14f, 0.14f), range(seed, 304, -0.14f, 0.14f)),
              out, tint * range(seed, 305, 0.82f, 1.1f), wet);
}

[[nodiscard]] float edgeZ(const IslandShape& island, float x) {
    const float t = std::clamp(x / kIslandRx, -0.98f, 0.98f);
    return island.center.y + kIslandRz * std::sqrt(1.0f - t * t);
}

} // namespace

void buildEdgeRocks(SceneBuilder& out, const EnvArt& art, const IslandShape& island) {
    const int n = static_cast<int>(island.outline.size());
    for (int i = 0; i < n; ++i) {
        const nu::Vec2 a = island.outline[static_cast<size_t>(i)];
        const nu::Vec2 b = island.outline[static_cast<size_t>((i + 1) % n)];
        if (a.y <= island.wallZ + 0.05f && b.y <= island.wallZ + 0.05f) {
            continue; // under the wall
        }
        nu::Vec2 out2 = glm::normalize((a + b) * 0.5f - island.center);
        const bool south = out2.y > 0.25f;
        const bool atSteps = std::abs(a.x) < 4.6f && a.y > island.center.y;
        for (int k = 0; k < 3; ++k) {
            const int id = i * 5 + k;
            if (atSteps && k < 2) {
                continue;
            }
            const float size = k == 0 ? range(id, 311, 1.0f, 2.3f) : range(id, 311, 0.7f, south ? 3.4f : 2.6f); // metres
            const float off = size * 0.40f + (k == 0 ? 0.1f : range(id, 312, 0.8f, south ? 4.5f : 7.0f));
            const nu::Vec2 p = a + (b - a) * hash01(id, 313) + out2 * off;
            const float d = outsideDistance(p, island);
            const float h = outskirtsHeight(p, out2, std::max(0.0f, d));
            const float wet = h < kInkWaterLevel + 0.5f ? 0.45f : 0.1f;
            rockAt(out, art, "rock", 6, id, {p.x, h - size * 0.10f, p.y}, size, nu::Vec3{0.95f}, wet, k == 0 ? 0.75f : 1.0f);
        }
    }
    // Loose boulders further out, thinning into the mist.
    for (int k = 0; k < 90; ++k) {
        const float a = range(k, 321, 0.0f, 2.0f * kPi);
        const nu::Vec2 dir{std::cos(a), std::sin(a)};
        if (dir.y < -0.72f) {
            continue; // the cliff behind the wall
        }
        const float d = range(k, 322, 5.0f, 26.0f);
        const nu::Vec2 p = island.center + dir * (1.0f / std::sqrt(dir.x * dir.x / (kIslandRx * kIslandRx) + dir.y * dir.y / (kIslandRz * kIslandRz)) + d);
        const float h = outskirtsHeight(p, dir, d);
        const float size = range(k, 323, 1.2f, 4.6f);
        if (h < kInkWaterLevel - 0.35f * size) {
            continue;
        }
        rockAt(out, art, "rock", 6, k + 2000, {p.x, h - size * 0.12f, p.y}, size, nu::Vec3{0.9f}, h < 0.0f ? 0.4f : 0.0f);
    }
}

void buildPaving(SceneBuilder& out, const IslandShape& island, nu::Vec2 landing, bool withLanding,
                 const GroundQuery& ground) {
    constexpr float kCell = 0.92f;
    constexpr float kGap = 0.035f;
    // The spawn landing: one big level slab with a clear margin of whole slabs around it. It has
    // its own collider (buildArenaGround), so he stands on it, not in it.
    constexpr nu::Vec2 kLandingHalf = kSpawnLandingHalf;
    MeshBuilder& slate = out[EnvMat::Slate];
    withLanding = withLanding && island.walkable(landing, 0.0f, false);
    if (withLanding) {
        const float y = ground.height(landing);
        BlockStyle style;
        style.seed = 77;
        style.bevel = 0.03f;
        style.jitter = 0.0f;
        slate.block(glm::translate(nu::Mat4{1.0f}, nu::Vec3{landing.x, y + kSpawnLandingTop - 0.1f, landing.y}),
                    {kLandingHalf.x * 2.0f, 0.2f, kLandingHalf.y * 2.0f}, nu::Vec3{1.05f, 1.04f, 1.0f}, style);
    }
    const auto site = [](int i, int j) {
        const int id = i * 1009 + j;
        return nu::Vec2{static_cast<float>(i) + range(id, 101, -0.34f, 0.34f), static_cast<float>(j) + range(id, 102, -0.30f, 0.30f)} * kCell;
    };
    const int ni = static_cast<int>(kIslandRx * 1.1f / kCell);
    const int j0 = static_cast<int>(std::floor(island.wallZ / kCell));
    const int j1 = static_cast<int>(std::ceil((island.center.y + kIslandRz * 1.1f) / kCell));
    std::vector<nu::Vec2> poly;
    for (int j = j0; j <= j1; ++j) {
        for (int i = -ni; i <= ni; ++i) {
            const int id = (j + 500) * 211 + i;
            const nu::Vec2 c = site(i, j);
            if (!island.walkable(c, 0.55f, false) || ground.keepClear(c, kCell * 0.62f)) {
                continue;
            }
            if (withLanding && std::abs(c.x - landing.x) < kLandingHalf.x + kCell * 0.5f && std::abs(c.y - landing.y) < kLandingHalf.y + kCell * 0.5f) {
                continue; // under the landing slab
            }
            const bool nearLanding = withLanding && glm::length((c - landing) / nu::Vec2{3.4f, 3.2f}) < 1.0f;
            const float mud = nearLanding ? 0.0f : wave(c.x * 0.9f, c.y * 0.9f, 3.0f);
            if (!nearLanding && (mud > range(id, 103, 0.60f, 0.74f) || hash01(id, 104) < 0.07f)) {
                continue; // broken paving: mud shows through
            }
            // The stone is its site's Voronoi cell: tightly fitted, no two alike.
            const float r = kCell * 1.3f;
            poly = {c + nu::Vec2{-r, -r}, c + nu::Vec2{r, -r}, c + nu::Vec2{r, r}, c + nu::Vec2{-r, r}};
            for (int dj = -2; dj <= 2; ++dj) {
                for (int di = -2; di <= 2; ++di) {
                    if (di == 0 && dj == 0) {
                        continue;
                    }
                    const nu::Vec2 o = site(i + di, j + dj);
                    const nu::Vec2 n = glm::normalize(o - c);
                    clipPolygon(poly, n, glm::dot((c + o) * 0.5f, n) - kGap * 0.5f - range(id, 105, 0.0f, 0.02f));
                }
            }
            if (poly.size() < 3) {
                continue;
            }
            // Tops stay low (the walking surface is y = 0) so feet don't visibly sink into them; in
            // waterlogged hollows they lie lower still, awash.
            const float sunk = smooth(0.50f, 0.66f, mud);
            const float top = ground.height(c) + 0.010f + range(id, 106, 0.0f, 0.018f) - 0.026f * sunk;
            float tone = range(id, 109, 0.78f, 1.12f);
            if (hash01(id, 110) < 0.18f) {
                tone *= 0.72f; // stained slab
            }
            const float shore = smooth(island.center.y + 0.5f * kIslandRz, island.center.y + 0.95f * kIslandRz, c.y);
            const float sunken = smooth(-0.1f, -1.0f, ground.height(c)); // basin floors: ink-stained
            tone *= (1.0f - 0.2f * shore) * (1.0f - 0.35f * sunken);
            const float warm = range(id, 111, -0.035f, 0.035f);
            const nu::Vec3 color{tone * (1.0f + warm), tone, tone * (1.0f - warm)};
            BlockStyle style;
            style.seed = id;
            style.bevel = 0.022f;
            style.wet = std::clamp(groundWetness(c, island) * 0.62f + 0.35f * sunken, 0.0f, 0.7f);
            const auto lay = [&](const std::vector<nu::Vec2>& outline, int salt) {
                const float lean = nearLanding ? 0.004f : 0.022f;
                slate.slab(outline, top - (salt > 0 ? 0.008f : 0.0f), {range(id, 107 + salt, -lean, lean), range(id, 117 + salt, -lean, lean)}, 0.15f, color, style);
            };
            if (hash01(id, 112) < 0.2f) { // cracked across
                const float a = range(id, 113, 0.0f, kPi);
                const nu::Vec2 n{std::cos(a), std::sin(a)};
                const float d = glm::dot(c, n) + range(id, 114, -0.12f, 0.12f);
                std::vector<nu::Vec2> other = poly;
                clipPolygon(poly, n, d - 0.008f);
                clipPolygon(other, -n, -d - 0.008f);
                lay(other, 1);
            }
            lay(poly, 0);
        }
    }
}

void buildLitter(SceneBuilder& out, const EnvArt& art, const IslandShape& island, nu::Vec2 landing, const GroundQuery& ground) {
    const auto spot = [&](int k, int salt) {
        return nu::Vec2{range(k, salt, -kIslandRx * 0.97f, kIslandRx * 0.97f),
                        range(k, salt + 1, island.wallZ + 0.6f, island.center.y + kIslandRz * 0.97f)};
    };
    const auto lane = [&](nu::Vec2 p) { return std::abs(p.x - landing.x) < 3.0f && std::abs(p.y - landing.y) < 4.0f; }; // the opening shot
    for (int k = 0; k < 1500; ++k) { // pebbles and chips, most of them where the paving has gone
        const nu::Vec2 p = spot(k, 51);
        const float mud = wave(p.x * 0.9f, p.y * 0.9f, 3.0f);
        if (lane(p) || !island.walkable(p, 0.35f, false) || ground.keepClear(p, 0.25f) || hash01(k, 53) > 0.3f + mud) {
            continue;
        }
        const float s = range(k, 54, 0.05f, 0.13f) * (hash01(k, 55) < 0.08f ? 1.9f : 1.0f);
        const float tone = range(k, 56, 0.6f, 1.15f);
        const bool pale = hash01(k, 57) < 0.45f;
        out[pale ? EnvMat::Limestone : EnvMat::Rock].stone(placed({p.x, ground.height(p) + s * 0.12f, p.y}, range(k, 58, 0.0f, 6.28f),
                                                                  {s * range(k, 59, 0.9f, 1.6f), s * range(k, 60, 0.5f, 0.85f), s}),
                                                           nu::Vec3{tone * (pale ? 0.75f : 1.25f)}, k, groundWetness(p, island) * 0.5f);
    }
    for (int k = 0; k < 420; ++k) { // dead grass in the cracks and along the edges
        const nu::Vec2 p = spot(k, 61);
        const float edge = std::abs(outsideDistance(p, island));
        const bool likely = edge < 4.0f || p.y < island.wallZ + 2.0f;
        if (lane(p) || !island.walkable(p, 0.15f, false) || ground.keepClear(p, 0.12f) || groundWetness(p, island) > 0.55f ||
            hash01(k, 63) > (likely ? 0.75f : 0.22f)) {
            continue;
        }
        const float s = range(k, 64, 0.6f, 1.15f) / kArenaScaleV2;
        art.merge("grass_" + std::to_string(k % 3), placed({p.x, ground.height(p), p.y}, range(k, 65, 0.0f, 6.28f), nu::Vec3{s}), out,
                  nu::Vec3{range(k, 66, 0.7f, 1.2f)});
    }
    for (int k = 0; k < 46; ++k) { // small spills of broken stone against the wall and out on the mud
        nu::Vec2 p = spot(k, 71);
        if (k % 2 == 0) {
            p.y = island.wallZ + range(k, 73, 0.25f, 0.8f);
        }
        if (lane(p) || std::abs(p.x) < 3.4f || !island.walkable(p, 0.1f, false) || ground.keepClear(p, 0.7f)) {
            continue;
        }
        rockAt(out, art, "rubble", 3, k + 4000, {p.x, ground.height(p) - 0.03f, p.y}, range(k, 74, 0.35f, 0.62f), nu::Vec3{0.9f}, 0.1f);
    }
}

void buildVeins(MeshBuilder& out, const IslandShape& island, const GroundQuery& ground) {
    const int count = static_cast<int>(island.outline.size());
    for (int v = 0; v < 14; ++v) {
        const int start = (count / 8) + static_cast<int>(hash01(v, 41) * static_cast<float>(count / 3));
        nu::Vec2 p = island.outline[static_cast<size_t>(start % count)];
        const nu::Vec2 dir = glm::normalize(island.center - p);
        float ang = std::atan2(dir.y, dir.x);
        constexpr int kSteps = 46;
        nu::Vec2 left{};
        nu::Vec2 right{};
        for (int k = 0; k <= kSteps; ++k) {
            const float t = static_cast<float>(k) / kSteps;
            ang += (wave(p.x * 3.1f, p.y * 3.1f, static_cast<float>(v)) - 0.5f) * 0.75f;
            const nu::Vec2 d{std::cos(ang), std::sin(ang)};
            const nu::Vec2 side{-d.y, d.x};
            const float width = (0.13f * (1.0f - t) + 0.012f) * (0.55f + 0.9f * wave(p.x * 7.0f, p.y * 7.0f, 2.0f + static_cast<float>(v)));
            const nu::Vec2 l = p + side * width;
            const nu::Vec2 r = p - side * width;
            if (k > 0 && !ground.keepClear(p, 0.3f)) {
                const float y = ground.height(p) + 0.032f; // over the slabs: it runs across them
                out.quad({left.x, y, left.y}, {right.x, y, right.y}, {r.x, y, r.y}, {l.x, y, l.y}, nu::Vec3{0.007f, 0.008f, 0.010f}, 1.0f);
            }
            left = l;
            right = r;
            p += d * 0.24f;
        }
    }
}

void buildShore(SceneBuilder& out, const EnvArt& art, const IslandShape& island) {
    MeshBuilder& stone = out[EnvMat::Limestone];
    // Steps down into Inkin below the spawn, cracked and partly gone.
    const float top = edgeZ(island, 0.0f) - 1.2f;
    for (int k = 0; k < 8; ++k) {
        const float z = top + static_cast<float>(k) * 0.62f;
        const float y = -0.17f * static_cast<float>(k);
        for (int b = -2; b <= 2; ++b) {
            const int id = k * 7 + b + 50;
            if (k > 1 && hash01(id, 131) < 0.18f) {
                continue;
            }
            const float w = 1.25f;
            BlockStyle style;
            style.seed = id;
            style.bevel = 0.045f;
            style.jitter = 0.02f;
            style.wet = std::clamp(0.12f * static_cast<float>(k), 0.0f, 0.6f);
            const nu::Mat4 m = placed({static_cast<float>(b) * w + range(id, 132, -0.05f, 0.05f), y - 0.6f, z + 0.31f},
                                      range(id, 133, -0.04f, 0.04f), nu::Vec3{1.0f}, range(id, 134, -0.03f, 0.05f));
            stone.block(m, {w - 0.03f, 1.2f, 0.68f}, nu::Vec3{range(id, 135, 0.75f, 0.98f) * (1.0f - 0.05f * static_cast<float>(k))}, style);
        }
    }
    // A collapsed slab pier, west of the steps, sliding under the ink: two slabs abreast.
    for (int k = 0; k < 12; ++k) {
        const int row = k / 2;
        const float side = k % 2 == 0 ? -1.0f : 1.0f;
        const float x = -9.0f + side * 0.85f + range(k, 141, -0.12f, 0.12f);
        const float z = edgeZ(island, -9.0f) - 0.8f + static_cast<float>(row) * 1.75f + side * 0.2f;
        BlockStyle style;
        style.seed = k + 900;
        style.bevel = 0.05f;
        style.jitter = 0.03f;
        style.wet = std::clamp(0.1f + 0.1f * static_cast<float>(row), 0.0f, 0.6f);
        style.bottom = true;
        const nu::Mat4 m = placed({x, -0.06f - 0.125f * static_cast<float>(row), z}, range(k, 142, -0.10f, 0.10f), nu::Vec3{1.0f},
                                  range(k, 143, 0.04f, 0.11f), range(k, 144, -0.09f, 0.09f));
        out[EnvMat::Slate].block(m, {1.62f, 0.34f, 1.7f}, nu::Vec3{range(k, 145, 0.85f, 1.1f)}, style);
    }
    // Mooring posts: the Ferryman's landing, rotting in the water.
    for (int k = 0; k < 19; ++k) {
        const float x = range(k, 151, -kIslandRx * 0.65f, kIslandRx * 0.65f);
        const float z = edgeZ(island, x) + range(k, 152, 1.4f, 9.0f);
        const float s = range(k, 153, 1.0f, 1.35f) / kArenaScaleV2;
        art.merge("post_" + std::to_string(k % 3), placed({x, -1.35f + range(k, 154, -0.35f, 0.25f), z}, range(k, 157, 0.0f, 6.28f), nu::Vec3{s}, range(k, 156, -0.26f, 0.26f)),
                  out, nu::Vec3{range(k, 155, 0.75f, 1.1f)}, 0.15f);
    }
}

void buildDistantRuins(SceneBuilder& out, const EnvArt& art, const IslandShape& island) {
    // Column groups and lone shafts standing in the mist, east and west (and a little south),
    // like the colonnades fading out at the reference's far left.
    for (int g = 0; g < 9; ++g) {
        const float side = g % 2 == 0 ? -1.0f : 1.0f;
        const float a = range(g, 161, -0.55f, 0.75f);
        const float dist = range(g, 162, kIslandRx + 9.0f, kIslandRx + 28.0f);
        const nu::Vec2 dir{side * std::cos(a), std::sin(a)};
        const nu::Vec2 c = island.center + dir * dist;
        const float ground = outskirtsHeight(c, glm::normalize(dir), outsideDistance(c, island));
        const float yaw = range(g, 164, 0.0f, kPi);
        const nu::Vec2 along{std::cos(yaw), -std::sin(yaw)};
        const float s = 1.0f / kArenaScaleV2;
        if (hash01(g, 169) < 0.6f) {
            art.merge("far_arch", placed({c.x, ground - 0.25f, c.y}, yaw, nu::Vec3{s}), out, nu::Vec3{0.95f});
        }
        const int columns = 1 + static_cast<int>(hash01(g, 163) * 3.0f);
        for (int k = 0; k < columns; ++k) {
            const int id = g * 13 + k;
            const nu::Vec2 p = c + along * (4.4f + static_cast<float>(k) * 2.6f);
            const char* piece = hash01(id, 165) < 0.4f ? "far_stub" : "far_pillar";
            art.merge(piece, placed({p.x, ground - 0.3f, p.y}, range(id, 166, 0.0f, 6.28f), nu::Vec3{s}, range(id, 167, -0.05f, 0.05f)), out,
                      nu::Vec3{range(id, 168, 0.8f, 1.0f)});
        }
        for (int k = 0; k < 4; ++k) {
            const int id = g * 13 + k + 500;
            const nu::Vec2 p = c + nu::Vec2{range(id, 171, -4.0f, 4.0f), range(id, 172, -4.0f, 4.0f)};
            rockAt(out, art, k % 2 == 0 ? "block" : "rubble", 3, id, {p.x, ground - 0.1f, p.y}, range(id, 173, 1.0f, 1.8f), nu::Vec3{0.9f});
        }
    }
}

void buildExitPath(SceneBuilder& out, const EnvArt& art, const IslandShape& island) {
    const float x1 = island.pathMax.x + 0.2f;
    const float zEnd = island.pathMin.y - 0.7f;
    // Paving: rows of worn slabs, their tops just under the walking surface (y = 0).
    int row = 0;
    for (float z = island.wallZ - 0.02f; z > zEnd; ++row) {
        const float depth = range(row, 401, 0.62f, 0.95f);
        float x = -x1;
        int col = 0;
        while (x < x1 - 0.05f) {
            const int id = row * 17 + col++ + 7000;
            float w = range(id, 402, 0.7f, 1.35f);
            if (x1 - x - w < 0.45f) {
                w = x1 - x;
            }
            BlockStyle style;
            style.seed = id;
            style.bevel = 0.035f;
            style.jitter = 0.014f;
            style.wet = std::clamp(0.15f + 0.5f * static_cast<float>(row) / 12.0f, 0.0f, 0.6f); // spray from the fall
            const float settle = range(id, 403, 0.0f, 0.02f);
            out[EnvMat::Slate].block(placed({x + w * 0.5f, 0.012f - settle - 0.15f, z - depth * 0.5f}, range(id, 404, -0.012f, 0.012f), nu::Vec3{1.0f},
                                            range(id, 405, -0.008f, 0.008f), range(id, 406, -0.008f, 0.008f)),
                                     {w - 0.03f, 0.3f, depth - 0.03f}, nu::Vec3{range(id, 407, 0.8f, 1.08f)}, style);
            x += w;
        }
        z -= depth;
    }
    MeshBuilder& stone = out[EnvMat::Limestone];
    for (const float side : {-1.0f, 1.0f}) {
        // A broken kerb wall: whole near the gate, down to stumps at the fall.
        float z = island.wallZ - 0.85f;
        int k = 0;
        while (z > zEnd) {
            const int id = 7600 + k++ + (side > 0.0f ? 300 : 0);
            const float len = range(id, 411, 0.55f, 1.15f);
            const float t = (island.wallZ - z) / (island.wallZ - zEnd);
            const int courses = hash01(id, 412) < 0.3f + 0.4f * t ? 1 : 2;
            for (int c = 0; c < courses; ++c) {
                BlockStyle style;
                style.seed = id * 3 + c;
                style.bevel = 0.045f;
                style.jitter = 0.02f;
                style.wet = 0.35f * t;
                const float h = c == 0 ? 0.42f : range(id, 413, 0.2f, 0.34f);
                stone.block(placed({side * (x1 + 0.30f), (c == 0 ? 0.0f : 0.40f) + h * 0.5f - 0.03f, z - len * 0.5f}, range(id + c, 414, -0.03f, 0.03f), nu::Vec3{1.0f}),
                            {0.5f, h, len - 0.03f}, nu::Vec3{range(id + c, 415, 0.72f, 0.98f)}, style);
            }
            z -= len;
        }
        // Coursed masonry carrying it, going down into the dark.
        for (int c = 0; c < 5; ++c) {
            float zz = island.wallZ - 0.4f - range(c, 421, 0.0f, 0.5f);
            int b = 0;
            while (zz > zEnd) {
                const int id = 8200 + c * 40 + b++ + (side > 0.0f ? 400 : 0);
                const float len = range(id, 422, 0.8f, 1.5f);
                BlockStyle style;
                style.seed = id;
                style.bevel = 0.05f;
                style.jitter = 0.02f;
                style.wet = 0.3f;
                stone.block(placed({side * (x1 + 0.25f), -0.34f - 0.62f * static_cast<float>(c), zz - len * 0.5f}, 0.0f, nu::Vec3{1.0f}),
                            {0.8f + range(id, 423, 0.0f, 0.08f), 0.6f, len - 0.03f}, nu::Vec3{range(id, 424, 0.55f, 0.85f) * (1.0f - 0.12f * static_cast<float>(c))}, style);
                zz -= len;
            }
        }
        // Crags shouldering up on both sides.
        for (int r = 0; r < 13; ++r) {
            const int id = 9000 + r + (side > 0.0f ? 50 : 0);
            const float t = static_cast<float>(r) / 12.0f;
            const float size = range(id, 431, 2.8f, 5.6f);
            const float x = side * (x1 + 0.75f + size * 0.36f + range(id, 432, 0.0f, 2.4f));
            rockAt(out, art, "rock", 6, id, {x, -2.6f + range(id, 433, -0.5f, 0.7f), island.wallZ - 1.0f - t * (island.wallZ - zEnd)}, size, nu::Vec3{0.85f}, 0.25f, 1.25f);
        }
        // The cliffs the ink pours between.
        for (int r = 0; r < 11; ++r) {
            const int id = 9100 + r + (side > 0.0f ? 50 : 0);
            const float up = static_cast<float>(r % 6) * 1.7f - 2.0f;
            const float size = range(id, 441, 4.2f, 6.5f);
            const float x = side * (4.0f + size * 0.28f + (r >= 6 ? 2.6f : 0.0f) + range(id, 442, 0.0f, 0.7f));
            rockAt(out, art, "rock", 6, id, {x, up, zEnd - 1.7f - range(id, 443, 0.0f, 1.2f)}, size, nu::Vec3{0.78f}, 0.4f, 1.15f);
        }
    }
    for (int r = 0; r < 7; ++r) { // the lip above, far enough back that the fall hangs clear
        const int id = 9200 + r;
        rockAt(out, art, "rock", 6, id, {-4.2f + 1.4f * static_cast<float>(r), 7.6f + range(id, 451, -0.3f, 0.6f), zEnd - 3.0f}, range(id, 452, 3.6f, 5.2f), nu::Vec3{0.75f}, 0.4f);
    }
}

void buildInkFall(MeshBuilder& out, const IslandShape& island) {
    const float z0 = island.pathMin.y - 1.55f;
    constexpr int kAcross = 24;
    constexpr int kDown = 14;
    for (int layer = 0; layer < 2; ++layer) {
        const float half = 4.6f - 0.7f * static_cast<float>(layer);
        const auto at = [&](int i, int j) {
            const float u = static_cast<float>(i) / kAcross;
            const float v = static_cast<float>(j) / kDown;
            const float x = (u * 2.0f - 1.0f) * half;
            const float y = 8.6f - v * 17.0f;
            const float bow = 0.35f * std::sin(u * 9.0f + static_cast<float>(layer) * 2.0f) * 0.4f + 1.1f * (u * 2.0f - 1.0f) * (u * 2.0f - 1.0f);
            const float arc = -1.2f * std::pow(std::max(0.0f, 1.0f - v * 3.0f), 2.0f); // it pours forward over the lip
            return nu::Vec3{x, y, z0 + bow + arc + 0.4f * static_cast<float>(layer)};
        };
        for (int j = 0; j < kDown; ++j) {
            for (int i = 0; i < kAcross; ++i) {
                const size_t base = out.verts.size();
                out.quad(at(i, j + 1), at(i + 1, j + 1), at(i + 1, j), at(i, j), nu::Vec3{1.0f});
                const int ii[4] = {i, i + 1, i + 1, i};
                const int jj[4] = {j + 1, j + 1, j, j};
                for (size_t k = 0; k < 4; ++k) {
                    const float u = static_cast<float>(ii[k]) / kAcross;
                    const nu::Vec3 p = out.verts[base + k].position;
                    const float solid = smooth(0.0f, 0.16f, std::min(u, 1.0f - u)); // ragged at the sides
                    out.verts[base + k].uv = {p.x * out.unit + 13.0f * static_cast<float>(layer), -p.y * out.unit};
                    out.verts[base + k].color = {solid, solid, solid, 1.0f};
                }
            }
        }
    }
}

} // namespace nine
