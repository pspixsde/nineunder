#include "arena_greybox.hpp"

#include "map_data.hpp"
#include "arena_dressing.hpp"
#include "procgen.hpp"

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
constexpr int kOutlinePoints = 96;
constexpr int kGroundRings = 10;
constexpr float kRadiusX = 21.0f;
constexpr float kRadiusZ = 23.5f;

[[nodiscard]] nu::Vec3 lerp3(const nu::Vec3& a, const nu::Vec3& b, float t) {
    return a + (b - a) * std::clamp(t, 0.0f, 1.0f);
}

[[nodiscard]] float smooth(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/// Ash ground colour: scorched patches, pale dust, ink-stained toward the southern shore.
[[nodiscard]] nu::Vec3 groundColor(float x, float z) {
    const int cell = static_cast<int>(std::floor(x * 1.7f)) * 7919 + static_cast<int>(std::floor(z * 1.7f));
    const float n = 0.5f + 0.25f * std::sin(x * 0.31f + z * 0.17f) + 0.2f * std::sin(x * 0.11f - z * 0.29f + 1.3f) +
                    0.15f * (hash01(cell, 3) - 0.5f);
    const nu::Vec3 scorched{0.07f, 0.072f, 0.075f}; // wet dark stone
    const nu::Vec3 ash{0.15f, 0.155f, 0.155f};
    const nu::Vec3 dust{0.22f, 0.22f, 0.21f};
    nu::Vec3 c = lerp3(scorched, ash, smooth(0.25f, 0.5f, n));
    c = lerp3(c, dust, smooth(0.72f, 0.95f, n));
    return lerp3(c, nu::Vec3{0.05f, 0.055f, 0.06f}, smooth(15.0f, 23.0f, z)); // ink-wet toward the shore
}

[[nodiscard]] float distanceToSegment(nu::Vec2 p, nu::Vec2 a, nu::Vec2 b) {
    const nu::Vec2 ab = b - a;
    const float len2 = glm::dot(ab, ab);
    const float t = len2 > 1.0e-6f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
    return glm::length(p - (a + ab * t));
}

/// Appends a triangle wound counter-clockwise as seen from the `outward` side.
void addTri(const std::vector<nu::Vertex>& v, std::vector<uint32_t>& idx, uint32_t a, uint32_t b, uint32_t c,
            const nu::Vec3& outward) {
    const nu::Vec3 face = glm::cross(v[b].position - v[a].position, v[c].position - v[a].position);
    if (glm::dot(face, outward) < 0.0f) {
        std::swap(b, c);
    }
    idx.push_back(a);
    idx.push_back(b);
    idx.push_back(c);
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
    void addBox(const nu::Vec3& half, const nu::Vec3& at, bool isStatic) { world.addBox(half * s, at * s, isStatic); }
    void addBox(const nu::Vec3& half, const nu::Vec3& at, const nu::Quat& q, bool isStatic) {
        world.addBox(half * s, at * s, q, isStatic);
    }
    void addPlane(const nu::Vec3& at, float size) { world.addPlane(at * s, size * s); }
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
                                  const SceneryMeshes& scenery, nu::Vec2 spawnXZ) {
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
        const float x = island.center.x + std::cos(a) * kRadiusX * r;
        const float z = std::max(wallZ, island.center.y + std::sin(a) * kRadiusZ * r);
        island.outline.emplace_back(x, z);
    }

    // ---- Island mesh: ground rings + cliff skirt into the mist --------------------------------
    std::vector<nu::Vertex> verts;
    std::vector<uint32_t> idx;
    const nu::Vec3 up{0.0f, 1.0f, 0.0f};
    const auto groundVertex = [&](float x, float z, float edge) {
        nu::Vertex v{};
        v.position = {x, 0.0f, z};
        v.normal = up;
        v.uv = {x * 0.25f, z * 0.25f};
        const nu::Vec3 c = groundColor(x, z) * (1.0f - 0.3f * smooth(0.85f, 1.0f, edge));
        v.color = {c, 1.0f};
        verts.push_back(v);
    };
    groundVertex(island.center.x, island.center.y, 0.0f);
    for (int k = 1; k <= kGroundRings; ++k) {
        const float t = static_cast<float>(k) / static_cast<float>(kGroundRings);
        for (const nu::Vec2& o : island.outline) {
            const nu::Vec2 p = island.center + (o - island.center) * t;
            groundVertex(p.x, p.y, t);
        }
    }
    const auto ringIndex = [](int ring, int i) {
        return static_cast<uint32_t>(1 + (ring - 1) * kOutlinePoints + ((i + kOutlinePoints) % kOutlinePoints));
    };
    for (int i = 0; i < kOutlinePoints; ++i) {
        addTri(verts, idx, 0, ringIndex(1, i), ringIndex(1, i + 1), up);
    }
    for (int k = 1; k < kGroundRings; ++k) {
        for (int i = 0; i < kOutlinePoints; ++i) {
            addTri(verts, idx, ringIndex(k, i), ringIndex(k + 1, i), ringIndex(k + 1, i + 1), up);
            addTri(verts, idx, ringIndex(k, i), ringIndex(k + 1, i + 1), ringIndex(k, i + 1), up);
        }
    }

    meshesOut.island = meshes.create(verts, idx);

    nu::DrawItem ground;
    ground.mesh = &meshesOut.island;
    ground.material.baseColor = {1.0f, 1.0f, 1.0f, 1.0f};
    ground.material.roughness = 0.95f;
    ground.castShadow = false;
    arena.draws.push_back(ground);

    // Physics floor (walls of colliders keep the player on the island).
    phys.addPlane({0.0f, 0.0f, -2.0f}, 80.0f);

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
        phys.addBox({len * 0.5f + 0.15f, 2.0f, 0.3f}, {c.x, 2.0f, c.y}, procgen::yawQuat(yaw), true);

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

    // ---- Ink veins seeping in from the shore, and scattered pebbles --------------------------
    for (int v = 0; v < 8; ++v) {
        const int start = (kOutlinePoints / 8) + static_cast<int>(hash01(v, 41) * (kOutlinePoints / 3));
        nu::Vec2 p = island.outline[static_cast<size_t>(start % kOutlinePoints)];
        nu::Vec2 dir = glm::normalize(island.center - p);
        float ang = std::atan2(dir.y, dir.x);
        for (int s = 0; s < 7; ++s) {
            ang += (hash01(v * 16 + s, 42) - 0.5f) * 1.1f;
            const float len = range(v * 16 + s, 43, 1.1f, 2.2f);
            const nu::Vec2 q = p + nu::Vec2{std::cos(ang), std::sin(ang)} * len;
            const nu::Vec2 m = (p + q) * 0.5f;
            const float width = range(v * 16 + s, 44, 0.08f, 0.16f) * (1.0f - static_cast<float>(s) * 0.09f);
            nu::DrawItem vein = box(cube, {m.x, 0.012f, m.y}, std::atan2(-(q.y - p.y), q.x - p.x),
                                    {len + width, 0.02f, width}, {0.012f, 0.013f, 0.016f}, 0.12f);
            vein.material.emissive = {0.0f, 0.0f, 0.0f, 1.0f}; // a wet seep: dark, glossy, unlit
            vein.castShadow = false;
            arena.draws.push_back(vein);
            p = q;
        }
    }
    for (int k = 0; k < 60; ++k) {
        const nu::Vec2 p{range(k, 51, -18.0f, 18.0f), range(k, 52, -17.0f, 22.0f)};
        const bool spawnLane = std::abs(p.x) < 4.0f && p.y > 16.0f; // the opening camera sits here
        if (spawnLane || !island.walkable(p, 1.0f, false)) {
            continue;
        }
        const float s = range(k, 53, 0.08f, 0.28f);
        const float tone = range(k, 54, 0.09f, 0.2f);
        nu::DrawItem pebble = box(cube, {p.x, s * 0.35f, p.y}, range(k, 55, 0.0f, kPi), {s, s * 0.7f, s * 1.2f},
                                  {tone, tone * 0.95f, tone * 0.92f});
        pebble.castShadow = false;
        arena.draws.push_back(pebble);
    }

    // ---- Wall toward Sun-Glint Vale: cobble, brick and bone, barred windows ------------------
    const float wallFace = wallZ - 0.35f; // wall centre line
    const nu::Vec3 stone{0.24f, 0.22f, 0.21f};
    const nu::Vec3 bone{0.42f, 0.38f, 0.31f};
    // The wall runs on past the island in both directions until the mist takes it.
    for (int i = -44; i <= 44; ++i) {
        if (std::abs(i) <= 1) {
            continue; // gate opening
        }
        const float x = static_cast<float>(i) * 1.45f;
        const float h = range(i + 60, 61, 6.0f, 7.6f);
        const float base = std::abs(i) > 11 ? -4.0f : 0.0f; // beyond the island the ground falls and rises
        const nu::Vec3 tint = lerp3(stone, bone, hash01(i + 60, 62) < 0.3f ? 0.6f : range(i + 60, 63, 0.0f, 0.2f));
        const bool window = i == -8 || i == -5 || i == 5 || i == 8 || (std::abs(i) > 11 && std::abs(i) % 5 == 0);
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
    phys.addBox({7.4f, 3.5f, 0.35f}, {-2.2f - 7.4f, 3.5f, wallFace}, true);
    phys.addBox({7.4f, 3.5f, 0.35f}, {2.2f + 7.4f, 3.5f, wallFace}, true);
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
        MeshBuilder paving;
        const nu::Vec2 landing = spawnXZ / kArenaScaleV2; // the build is in v1 units
        buildPaving(paving, island, landing);
        if (island.walkable(landing, 0.0f, false)) {
            phys.addBox({kSpawnLandingHalf.x, kSpawnLandingTop * 0.5f, kSpawnLandingHalf.y},
                        {landing.x, kSpawnLandingTop * 0.5f, landing.y}, true);
        }
        merged(paving, meshesOut.paving, 0.55f, 0.0f, false); // damp stone
        MeshBuilder puddles;
        buildPuddles(puddles, island);
        merged(puddles, meshesOut.puddles, 0.05f, 0.7f, false);
        if (!puddles.empty()) {
            arena.draws.back().material.mapFlags = nu::kMapWater;
        }
        MeshBuilder shoreRock;
        MeshBuilder shoreTimber;
        buildShore(shoreRock, shoreTimber, island);
        merged(shoreRock, meshesOut.shoreStone, 0.85f, 0.0f, true);
        merged(shoreTimber, meshesOut.shoreWood, 0.75f, 0.0f, true);
        MeshBuilder ruins;
        buildDistantRuins(ruins, island);
        merged(ruins, meshesOut.distant, 0.9f, 0.0f, false);
    }
    // Inkin: one still, black sheet to the horizon (the land above it hides it inland).
    nu::DrawItem river = box(cube, {0.0f, kInkWaterLevel - 0.2f, 40.0f}, 0.0f, {700.0f, 0.4f, 700.0f},
                             {0.006f, 0.007f, 0.009f}, 0.05f);
    river.material.metallic = 0.6f;
    river.material.mapFlags = nu::kMapWater;
    river.castShadow = false;
    arena.draws.push_back(river);

    scaleArena(arena, kArenaScaleV2);
    NU_LOG_INFO("Arena I: island ({} outline pts), wall + gate, path, shore; {} static draws", island.outline.size(),
                arena.draws.size());
    return arena;
}

} // namespace nine
