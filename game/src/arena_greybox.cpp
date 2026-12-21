#include "arena_greybox.hpp"

#include "map_data.hpp"
#include "arena_dressing.hpp"
#include "procgen.hpp"
#include "surface.hpp"

#include "nu/core/log.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace nine {
namespace {

using procgen::hash01;
using procgen::range;
using procgen::trs;

constexpr float kPi = 3.14159265f;
constexpr int kOutlinePoints = 128;

[[nodiscard]] nu::Vec3 lerp3(const nu::Vec3& a, const nu::Vec3& b, float t) {
    return a + (b - a) * std::clamp(t, 0.0f, 1.0f);
}

[[nodiscard]] float distanceToSegment(nu::Vec2 p, nu::Vec2 a, nu::Vec2 b) {
    const nu::Vec2 ab = b - a;
    const float len2 = glm::dot(ab, ab);
    const float t = len2 > 1.0e-6f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
    return glm::length(p - (a + ab * t));
}

nu::DrawItem box(const nu::GpuMesh& cube, const nu::Vec3& center, float yaw, const nu::Vec3& size, const nu::Vec3& color,
                 float roughness = 0.9f) {
    nu::DrawItem d;
    d.mesh = &cube;
    d.transform = trs(center, yaw, size);
    d.material.baseColor = {color, 1.0f};
    d.material.roughness = roughness;
    return d;
}

/// The arena is authored in v1 units (a 1.8 m hero) and scaled up once, at the end of the build,
/// to the v2 footprint (kArenaScaleV2, docs/LEVELS.md). Colliders go through this wrapper.
struct ScaledPhysics {
    nu::PhysicsWorld& world;
    float s;
    Surface surface = Surface::Stone; ///< Given to the bodies added next.
    void addBox(const nu::Vec3& half, const nu::Vec3& at, bool isStatic) {
        world.setUserData(world.addBox(half * s, at * s, isStatic), surfaceUserData(surface));
    }
    void addBox(const nu::Vec3& half, const nu::Vec3& at, const nu::Quat& q, bool isStatic) {
        world.setUserData(world.addBox(half * s, at * s, q, isStatic), surfaceUserData(surface));
    }
};

void scaleArena(ArenaGreybox& arena, float s) {
    const nu::Mat4 m = glm::scale(nu::Mat4{1.0f}, nu::Vec3{s});
    for (nu::DrawItem& d : arena.draws) {
        d.transform = m * d.transform;
    }
    arena.gate.transform = m * arena.gate.transform;
    arena.gateRunes.transform = m * arena.gateRunes.transform;
    for (nu::PointLight& l : arena.lights) {
        l.position *= s;
        l.radius *= s;
    }
    arena.gateCenter *= s;
    arena.gateHalfExtents *= s;
    IslandShape& is = arena.island;
    for (nu::Vec2& o : is.outline) {
        o *= s;
    }
    is.center *= s;
    is.wallZ *= s;
    is.pathMin *= s;
    is.pathMax *= s;
}

} // namespace

void IslandShape::bounds(nu::Vec2& outMin, nu::Vec2& outMax) const {
    outMin = nu::Vec2{1.0e9f};
    outMax = nu::Vec2{-1.0e9f};
    for (const nu::Vec2& o : outline) {
        outMin = glm::min(outMin, o);
        outMax = glm::max(outMax, o);
    }
}

IslandShape IslandShape::scaled(float s) const {
    IslandShape out = *this;
    for (nu::Vec2& o : out.outline) {
        o *= s;
    }
    out.center *= s;
    out.wallZ *= s;
    out.pathMin *= s;
    out.pathMax *= s;
    return out;
}

bool IslandShape::walkable(nu::Vec2 p, float margin, bool includePath) const {
    if (includePath && p.x >= pathMin.x + margin && p.x <= pathMax.x - margin && p.y >= pathMin.y + margin &&
        p.y <= wallZ + 2.0f) {
        return true;
    }
    // Even-odd point-in-polygon, then keep `margin` clear of every edge.
    bool inside = false;
    const size_t n = outline.size();
    for (size_t i = 0, j = n - 1; i < n; j = i++) {
        const nu::Vec2 a = outline[i];
        const nu::Vec2 b = outline[j];
        if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x) {
            inside = !inside;
        }
    }
    if (!inside) {
        return false;
    }
    if (margin > 0.0f) {
        for (size_t i = 0, j = n - 1; i < n; j = i++) {
            if (distanceToSegment(p, outline[j], outline[i]) < margin) {
                return false;
            }
        }
    }
    return true;
}

nu::Vec3 IslandShape::clampInside(const nu::Vec3& p, float margin) const {
    const nu::Vec2 flat{p.x, p.z};
    if (walkable(flat, margin, false)) {
        return p;
    }
    // Binary search on the line toward the centre (fraction 1 = centre, assumed walkable).
    float inside = 1.0f;
    float outside = 0.0f;
    for (int i = 0; i < 18; ++i) {
        const float mid = (outside + inside) * 0.5f;
        if (walkable(flat + (center - flat) * mid, margin, false)) {
            inside = mid;
        } else {
            outside = mid;
        }
    }
    const nu::Vec2 q = flat + (center - flat) * inside;
    return {q.x, p.y, q.y};
}

ArenaGreybox buildArenaOneGreybox(nu::MeshFactory& meshes, nu::PhysicsWorld& physics, ArenaMeshes& meshesOut,
                                  const SceneryMeshes& scenery) {
    ArenaGreybox arena;
    ScaledPhysics phys{physics, kArenaScaleV2};
    IslandShape& island = arena.island;
    const nu::GpuMesh& cube = *scenery.cube;
    const float wallZ = island.wallZ;

    // ---- Outline: noisy ellipse, north side cut flat by the wall -------------------------------
    island.outline.reserve(kOutlinePoints);
    for (int i = 0; i < kOutlinePoints; ++i) {
        const float a = static_cast<float>(i) / static_cast<float>(kOutlinePoints) * 2.0f * kPi;
        const float r = 1.0f + 0.05f * std::sin(3.0f * a + 0.7f) + 0.035f * std::sin(7.0f * a + 2.1f) +
                        0.04f * (hash01(i, 11) - 0.5f);
        const float x = island.center.x + std::cos(a) * kIslandRadiusX * r;
        const float z = std::max(wallZ, island.center.y + std::sin(a) * kIslandRadiusZ * r);
        island.outline.emplace_back(x, z);
    }

    // ---- Edge: invisible fence + broken rubble ---------------------------------------------
    for (int i = 0; i < kOutlinePoints; ++i) {
        const nu::Vec2 a = island.outline[static_cast<size_t>(i)];
        const nu::Vec2 b = island.outline[static_cast<size_t>((i + 1) % kOutlinePoints)];
        if (a.y <= wallZ + 0.05f && b.y <= wallZ + 0.05f) {
            continue; // under the wall
        }
        const nu::Vec2 d = b - a;
        const float len = glm::length(d);
        if (len < 1.0e-3f) {
            continue;
        }
        nu::Vec2 n{d.y, -d.x};
        n /= len;
        const nu::Vec2 mid = (a + b) * 0.5f;
        if (glm::dot(n, mid - island.center) < 0.0f) {
            n = -n;
        }
        const nu::Vec2 c = mid + n * 0.3f;
        const float yaw = std::atan2(-d.y, d.x);
        phys.surface = Surface::Invisible;
        phys.addBox({len * 0.5f + 0.15f, 2.0f, 0.3f}, {c.x, 2.0f, c.y}, procgen::yawQuat(yaw), true);
        phys.surface = Surface::Stone;

        const bool atSteps = std::abs(a.x) < 5.5f && a.y > island.center.y; // keep the landing clear
        if (i % 2 == 0 && !atSteps) {
            const nu::Vec2 s = a - n * 0.45f;
            const float h = range(i, 31, 0.25f, 0.85f);
            const nu::Vec3 size{range(i, 32, 0.4f, 1.1f), h, range(i, 33, 0.4f, 0.9f)};
            const float tone = range(i, 34, 0.1f, 0.15f);
            arena.draws.push_back(box(cube, {s.x, h * 0.5f - 0.05f, s.y}, range(i, 35, 0.0f, kPi),
                                      size, {tone, tone * 0.95f, tone * 0.95f}));
        }
    }

    // ---- Wall toward Sun-Glint Vale: cobble, brick and bone, barred windows ------------------
    const float wallFace = wallZ - 0.35f; // wall centre line
    const nu::Vec3 stone{0.24f, 0.22f, 0.21f};
    const nu::Vec3 bone{0.42f, 0.38f, 0.31f};
    // Where the wall meets the island's edge (the ellipse at the wall line).
    const float wallRel = (wallZ - island.center.y) / kIslandRadiusZ;
    const float islandHalfSpan = kIslandRadiusX * std::sqrt(std::max(0.0f, 1.0f - wallRel * wallRel));
    // The wall runs on past the island in both directions until the mist takes it.
    for (int i = -54; i <= 54; ++i) {
        if (std::abs(i) <= 1) {
            continue; // gate opening
        }
        const float x = static_cast<float>(i) * 1.45f;
        const float h = range(i + 60, 61, 6.0f, 7.6f);
        const bool beyond = std::abs(x) > islandHalfSpan + 2.0f;
        const float base = beyond ? -4.0f : 0.0f; // beyond the island the ground falls and rises
        const nu::Vec3 tint = lerp3(stone, bone, hash01(i + 60, 62) < 0.3f ? 0.6f : range(i + 60, 63, 0.0f, 0.2f));
        const bool window = i == -8 || i == -5 || i == 5 || i == 8 || (beyond && std::abs(i) % 5 == 0);
        if (window) {
            constexpr float kSill = 2.0f;
            constexpr float kLintel = 3.4f;
            arena.draws.push_back(box(cube, {x, (kSill + base) * 0.5f, wallFace}, 0.0f, {1.5f, kSill - base, 0.7f}, tint));
            arena.draws.push_back(box(cube, {x, (kLintel + h) * 0.5f, wallFace}, 0.0f, {1.5f, h - kLintel, 0.7f}, tint));
            // The vale, glimpsed: warm green-gold light behind the bars.
            nu::DrawItem vale = box(cube, {x, (kSill + kLintel) * 0.5f, wallFace - 0.45f}, 0.0f,
                                    {1.1f, kLintel - kSill, 0.08f}, {0.75f, 0.85f, 0.45f});
            vale.material.emissive = {1.3f, 1.45f, 0.6f, 1.0f};
            vale.castShadow = false;
            arena.draws.push_back(vale);
            for (int b = -1; b <= 1; ++b) {
                arena.draws.push_back(box(cube, {x + static_cast<float>(b) * 0.36f, (kSill + kLintel) * 0.5f, wallFace},
                                          0.0f, {0.07f, kLintel - kSill, 0.07f}, {0.08f, 0.07f, 0.07f}, 0.5f));
            }
        } else {
            arena.draws.push_back(box(cube, {x, (h + base) * 0.5f, wallFace}, 0.0f, {1.5f, h - base, 0.7f}, tint));
        }
        if (hash01(i + 60, 64) < 0.45f) { // bone inlay band
            const float y = range(i + 60, 65, 0.8f, h - 1.0f);
            if (!window || y < 1.8f || y > 3.6f) {
                arena.draws.push_back(box(cube, {x, y, wallFace + 0.36f}, 0.0f, {1.3f, 0.16f, 0.06f}, bone, 0.7f));
            }
        }
        if (std::abs(i) % 4 == 3) { // buttress
            nu::DrawItem b;
            b.mesh = scenery.cylinder;
            b.transform = trs({x, (h + 0.6f) * 0.5f, wallFace + 0.45f}, 0.0f, {1.1f, h + 0.6f, 1.1f});
            b.material.baseColor = {stone * 0.85f, 1.0f};
            b.material.roughness = 0.9f;
            arena.draws.push_back(b);
            phys.addBox({0.55f, (h + 0.6f) * 0.5f, 0.55f}, {x, (h + 0.6f) * 0.5f, wallFace + 0.45f}, true);
        }
    }
    const float wallHalf = (islandHalfSpan + 3.0f - 2.2f) * 0.5f; // from the gate posts past the island edge
    phys.addBox({wallHalf, 3.5f, 0.35f}, {-2.2f - wallHalf, 3.5f, wallFace}, true);
    phys.addBox({wallHalf, 3.5f, 0.35f}, {2.2f + wallHalf, 3.5f, wallFace}, true);
    arena.lights.push_back({{-9.5f, 2.7f, wallZ + 1.2f}, 7.0f, {1.0f, 0.9f, 0.55f}, 2.2f});
    arena.lights.push_back({{9.5f, 2.7f, wallZ + 1.2f}, 7.0f, {1.0f, 0.9f, 0.55f}, 2.2f});

    // Gate frame: two pillars and a lintel; the gate itself is animated by the encounter.
    for (int side = -1; side <= 1; side += 2) {
        nu::DrawItem post;
        post.mesh = &cube;
        const nu::Vec3 at{static_cast<float>(side) * 2.7f, 3.6f, wallFace + 0.2f};
        post.transform = trs(at, 0.0f, {1.0f, 7.2f, 1.2f});
        post.material.baseColor = {stone * 0.85f, 1.0f};
        post.material.roughness = 0.75f;
        arena.draws.push_back(post);
        phys.addBox({0.5f, 3.6f, 0.5f}, at, true);
    }
    arena.draws.push_back(box(cube, {0.0f, 7.4f, wallFace + 0.2f}, 0.0f, {6.6f, 0.9f, 1.1f}, stone * 0.9f));

    arena.gateHalfExtents = {2.25f, 2.6f, 0.3f};
    arena.gateCenter = {0.0f, 2.6f, wallFace};
    {
        MeshBuilder gate;
        buildGate(gate, arena.gateHalfExtents);
        meshesOut.gate = meshes.create(gate.verts, gate.indices);
        arena.gate.mesh = &meshesOut.gate;
        arena.gate.transform = glm::translate(nu::Mat4{1.0f}, arena.gateCenter);
        arena.gate.material.baseColor = {1.0f, 1.0f, 1.0f, 1.0f};
        arena.gate.material.roughness = 0.8f;
    }
    arena.gateRunes = box(cube, arena.gateCenter + nu::Vec3{0.0f, 1.0f, 0.32f}, 0.0f, {3.6f, 0.14f, 0.05f},
                          {0.2f, 0.06f, 0.02f});
    arena.gateRunes.material.emissive = {4.0f, 1.1f, 0.2f, 1.0f};
    arena.gateRunes.castShadow = false;
    arena.lights.push_back({{0.0f, 3.6f, wallZ + 0.8f}, 9.0f, {1.0f, 0.4f, 0.12f}, 4.0f});

    // ---- Behind the gate: a narrow path to the ink fall ---------------------------------------
    const float pathLen = wallZ - island.pathMin.y;
    arena.draws.push_back(box(cube, {0.0f, -0.25f, (wallZ + island.pathMin.y) * 0.5f}, 0.0f,
                              {island.pathMax.x * 2.0f + 0.4f, 0.5f, pathLen + 1.0f}, {0.12f, 0.11f, 0.12f}));
    {
        // The floor he walks on: from inside the arena (it overlaps the ground mesh, so there is
        // no seam under the gate) to past the ink fall. Its top is the walking surface, y = 0.
        const float from = wallZ + 0.8f;
        const float to = island.pathMin.y - 1.0f;
        phys.addBox({island.pathMax.x + 0.7f, 0.5f, (from - to) * 0.5f}, {0.0f, -0.5f, (from + to) * 0.5f}, true);
    }
    phys.surface = Surface::Invisible; // the path's edges and its end hold him in, nothing else
    for (int side = -1; side <= 1; side += 2) {
        const float x = static_cast<float>(side) * (island.pathMax.x + 0.35f);
        phys.addBox({0.25f, 1.5f, pathLen * 0.5f + 0.5f}, {x, 1.5f, (wallZ + island.pathMin.y) * 0.5f}, true);
        for (int k = 0; k < 6; ++k) {
            const float z = wallZ - 0.8f - static_cast<float>(k) * pathLen / 6.0f;
            const float h = range(k + side * 10 + 30, 71, 0.2f, 0.6f);
            arena.draws.push_back(box(cube, {x, h * 0.5f, z}, range(k + side * 10 + 30, 72, -0.4f, 0.4f),
                                      {0.5f, h, range(k + side * 10 + 30, 73, 0.6f, 1.2f)}, {0.11f, 0.1f, 0.1f}));
        }
    }
    phys.addBox({2.6f, 2.0f, 0.3f}, {0.0f, 2.0f, island.pathMin.y - 0.4f}, true);
    phys.surface = Surface::Stone;
    nu::DrawItem inkFall = box(cube, {0.0f, -4.0f, island.pathMin.y - 1.0f}, 0.0f, {9.0f, 14.0f, 0.4f},
                               {0.01f, 0.011f, 0.014f}, 0.1f);
    inkFall.material.emissive = {0.01f, 0.012f, 0.016f, 1.0f};
    inkFall.material.metallic = 0.6f;
    inkFall.castShadow = false;
    arena.draws.push_back(inkFall);


    // ---- Inkin, the shore and the outskirts: the world runs on into the mist ------------------
    const auto merged = [&](MeshBuilder& mb, nu::GpuMesh& mesh, float roughness, float metallic, bool shadow) {
        if (mb.empty()) {
            return;
        }
        mesh = meshes.create(mb.verts, mb.indices);
        nu::DrawItem d;
        d.mesh = &mesh;
        d.material.baseColor = {1.0f, 1.0f, 1.0f, 1.0f};
        d.material.roughness = roughness;
        d.material.metallic = metallic;
        d.castShadow = shadow;
        arena.draws.push_back(d);
    };
    {
        MeshBuilder outskirts;
        buildOutskirts(outskirts, island);
        merged(outskirts, meshesOut.outskirts, 0.95f, 0.0f, false);
        // Shots that fly past the edge land on the outskirts instead of passing through the hills.
        std::vector<nu::Vec3> collision;
        collision.reserve(outskirts.verts.size());
        for (const nu::Vertex& v : outskirts.verts) {
            collision.push_back(v.position * kArenaScaleV2);
        }
        physics.setUserData(physics.addMesh(collision, outskirts.indices), surfaceUserData(Surface::Stone));
        MeshBuilder shoreRock;
        MeshBuilder shoreTimber;
        buildShore(shoreRock, shoreTimber, island);
        merged(shoreRock, meshesOut.shoreStone, 0.85f, 0.0f, true);
        merged(shoreTimber, meshesOut.shoreWood, 0.75f, 0.0f, true);
        MeshBuilder ruins;
        buildDistantRuins(ruins, island);
        merged(ruins, meshesOut.distant, 0.9f, 0.0f, false);
    }
    // Inkin: one still, black sheet to the horizon. It starts at the island's edge (the land
    // above it hides it inland), so it never fills a sunken court.
    {
        MeshBuilder inkin;
        const nu::Vec3 ink{0.006f, 0.007f, 0.009f};
        const size_t n = island.outline.size();
        for (size_t i = 0; i < n; ++i) {
            const nu::Vec2 a = island.outline[i];
            const nu::Vec2 b = island.outline[(i + 1) % n];
            const nu::Vec2 farA = island.center + glm::normalize(a - island.center) * 330.0f;
            const nu::Vec2 farB = island.center + glm::normalize(b - island.center) * 330.0f;
            const float y = kInkWaterLevel;
            inkin.quad({a.x, y, a.y}, {farA.x, y, farA.y}, {farB.x, y, farB.y}, {b.x, y, b.y}, ink);
        }
        // Face up whichever way the outline runs.
        for (size_t k = 0; k + 3 < inkin.verts.size(); k += 4) {
            if (inkin.verts[k].normal.y < 0.0f) {
                for (size_t c = k; c < k + 4; ++c) {
                    inkin.verts[c].normal = -inkin.verts[c].normal;
                }
                const size_t tri = k / 4 * 6;
                std::swap(inkin.indices[tri + 1], inkin.indices[tri + 2]);
                std::swap(inkin.indices[tri + 4], inkin.indices[tri + 5]);
            }
        }
        merged(inkin, meshesOut.inkin, 0.05f, 0.6f, false);
        arena.draws.back().material.mapFlags = nu::kMapWater;
    }

    scaleArena(arena, kArenaScaleV2);
    NU_LOG_INFO("Arena I: island ({} outline pts), wall + gate, path, shore; {} static draws", island.outline.size(),
                arena.draws.size());
    return arena;
}

} // namespace nine
