#include "arena_greybox.hpp"

#include "map_data.hpp"
#include "arena_dressing.hpp"
#include "procgen.hpp"
#include "surface.hpp"

#include "nu/core/log.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <iterator>
#include <utility>

namespace nine {
namespace {

using procgen::hash01;
using procgen::trs;

constexpr float kPi = 3.14159265f;
constexpr int kOutlinePoints = 176;
constexpr float kBayWidth = 5.8f; ///< The wall kit's bays, 7.54 m, in v1 units.
constexpr int kWindowBays[] = {1, 3}; ///< Bays (counted from the gate) with barred windows.

[[nodiscard]] float distanceToSegment(nu::Vec2 p, nu::Vec2 a, nu::Vec2 b) {
    const nu::Vec2 ab = b - a;
    const float len2 = glm::dot(ab, ab);
    const float t = len2 > 1.0e-6f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
    return glm::length(p - (a + ab * t));
}

/// The arena is authored in v1 units (a 1.8 m hero) and scaled up once, at the end of the build,
/// to the v2 footprint (kArenaScaleV2, docs/LEVELS.md). Colliders go through this wrapper.
struct ScaledPhysics {
    nu::PhysicsWorld& world;
    float s;
    Surface surface = Surface::Stone; ///< Given to the bodies added next.
    BodyUse use = BodyUse::All;       ///< The same.
    void addBox(const nu::Vec3& half, const nu::Vec3& at, bool isStatic) {
        world.setUserData(world.addBox(half * s, at * s, isStatic), surfaceUserData(surface, use));
    }
    void addBox(const nu::Vec3& half, const nu::Vec3& at, const nu::Quat& q, bool isStatic) {
        world.setUserData(world.addBox(half * s, at * s, q, isStatic), surfaceUserData(surface, use));
    }
};

void scaleArena(ArenaGreybox& arena, float s) {
    const nu::Mat4 m = glm::scale(nu::Mat4{1.0f}, nu::Vec3{s});
    for (auto* draws : {&arena.draws, &arena.land, &arena.beyond}) {
        for (nu::DrawItem& d : *draws) {
            d.transform = m * d.transform;
        }
    }
    for (auto* lights : {&arena.lights, &arena.beyondLights, &arena.valeLights}) {
        for (nu::PointLight& l : *lights) {
            l.position *= s;
            l.radius *= s;
        }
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
    is.fallZ *= s;
}

/// Moves the triangles behind the wall (z below `z`) out of `scene`.
[[nodiscard]] SceneBuilder takeBeyond(SceneBuilder& scene, float z) {
    SceneBuilder out(kArenaScaleV2);
    for (size_t m = 0; m < kEnvMatCount; ++m) {
        MeshBuilder& from = scene.parts[m];
        MeshBuilder& to = out.parts[m];
        std::vector<uint32_t> kept;
        std::vector<uint32_t> moved(from.verts.size(), UINT32_MAX);
        for (size_t i = 0; i + 2 < from.indices.size(); i += 3) {
            const uint32_t* tri = &from.indices[i];
            const float mid = (from.verts[tri[0]].position.z + from.verts[tri[1]].position.z + from.verts[tri[2]].position.z) / 3.0f;
            for (int k = 0; k < 3; ++k) {
                if (mid >= z) {
                    kept.push_back(tri[k]);
                    continue;
                }
                uint32_t& at = moved[tri[k]];
                if (at == UINT32_MAX) {
                    at = static_cast<uint32_t>(to.verts.size());
                    to.verts.push_back(from.verts[tri[k]]);
                }
                to.indices.push_back(at);
            }
        }
        from.indices = std::move(kept);
    }
    return out;
}

[[nodiscard]] float smooth(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/// The Wardens' den: the bluff from the kit, what stops him at its mouth, and the dark inside.
void buildDen(ArenaGreybox& arena, nu::MeshFactory& meshes, nu::PhysicsWorld& physics, MeshPool& pool, const EnvArt& art) {
    WardenDen& den = arena.den;
    den.mouth = {kDenMouth.x, 0.0f, kDenMouth.y};
    den.facing = {kDenFacing.x, 0.0f, kDenFacing.y};
    den.yaw = std::atan2(kDenFacing.x, kDenFacing.y);
    const nu::Quat turn = procgen::yawQuat(den.yaw);
    const auto at = [&](const nu::Vec3& local) { return den.mouth + turn * (local * kDenScale); }; // z: out of the mouth
    for (size_t k = 0; k < 2; ++k) {
        const float side = k == 0 ? -1.0f : 1.0f;
        den.inside[k] = den.mouth + turn * nu::Vec3{side * 1.8f, 0.0f, -6.0f};
        den.outside[k] = den.mouth + turn * nu::Vec3{side * 2.6f, 0.0f, 5.0f};
    }

    const nu::Mat4 place = trs(den.mouth, den.yaw, nu::Vec3{kDenScale});
    art.append("den", place, arena.draws);
    art.append("den_chains", place, den.chains);
    art.addShotBodies("den", den.mouth, turn, kDenScale, physics);
    // Somebody was left to starve in the gibbet on the watch beam (it hangs off the kit's chain).
    const nu::Vec3 gibbet = at({-7.33f, 4.05f, 1.02f});
    for (const char* piece : {"cage_1", "cage_bones"})
        art.append(piece, trs(gibbet, den.yaw + 0.35f, nu::Vec3{kDenScale}), arena.draws);

    // Nobody gets in: one solid block fills the mouth from jamb to jamb and stands higher than anyone can
    // climb. It ends in front of the chains, so the camera never sits among them. Shots fly on into the dark.
    const uint64_t shut = surfaceUserData(Surface::Stone, BodyUse::Movement);
    physics.setUserData(physics.addBox({kDenFrontHalf, 6.0f * kDenScale, 3.5f * kDenScale}, at({0.0f, 6.0f, -2.9f}), turn, true), shut);
    // The dark swallows them, as ink does: no scorch glows in there to show how deep it is.
    physics.setUserData(physics.addBox(nu::Vec3{5.0f, 4.0f, 0.2f} * kDenScale, at({0.0f, 4.0f, -5.4f}), turn, true), surfaceUserData(Surface::Ink, BodyUse::Shots));

    // The dark itself. The kit's throat is painted black further in; these sheets thicken on the way there, so
    // that neither fire nor Scoriath's own glow reaches anything, and whoever walks out comes out of nothing.
    MeshBuilder sheet;
    sheet.quad({-5.0f, -0.1f, 0.0f}, {5.0f, -0.1f, 0.0f}, {5.0f, 8.0f, 0.0f}, {-5.0f, 8.0f, 0.0f}, nu::Vec3{1.0f});
    const nu::GpuMesh* const mesh = pool.add(meshes, sheet);
    constexpr std::array<nu::Vec2, 6> kSheets{{{-1.5f, 0.30f}, {-2.1f, 0.42f}, {-2.7f, 0.55f}, {-3.3f, 0.7f}, {-3.9f, 0.85f}, {-4.5f, 1.0f}}}; // z, alpha
    for (const nu::Vec2& s : kSheets) {
        nu::DrawItem d;
        d.mesh = mesh;
        d.transform = trs(at({0.0f, 0.0f, s.x}), den.yaw, nu::Vec3{kDenScale});
        d.material.baseColor = {0.0f, 0.0f, 0.0f, s.y};
        d.material.roughness = 1.0f;
        d.material.metallic = 0.0f;
        d.castShadow = false;
        d.blend = s.y < 1.0f ? nu::BlendMode::Alpha : nu::BlendMode::Opaque;
        arena.draws.push_back(d);
    }
}

} // namespace

float islandReach(nu::Vec2 dir) {
    return std::pow(std::pow(std::abs(dir.x) / kIslandRadiusX, kIslandPower) + std::pow(std::abs(dir.y) / kIslandRadiusZ, kIslandPower),
                    -1.0f / kIslandPower);
}

float islandHalfWidth(float z, float centerZ) {
    const float rel = std::min(1.0f, std::abs(z - centerZ) / kIslandRadiusZ);
    return kIslandRadiusX * std::pow(1.0f - std::pow(rel, kIslandPower), 1.0f / kIslandPower);
}

nu::Vec2 toDen(nu::Vec2 p) {
    const nu::Vec2 d = p - kDenMouth;
    return {d.x * kDenFacing.y - d.y * kDenFacing.x, glm::dot(d, kDenFacing)};
}

bool inDen(nu::Vec2 p, float margin) {
    const nu::Vec2 q = toDen(p);
    return std::abs(q.x) < kDenFrontHalf + 4.0f * kDenScale + margin && q.y < 0.5f * kDenScale + margin && q.y > -kDenDepth - margin;
}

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
    out.fallZ *= s;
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

ArenaGreybox buildArenaOneGreybox(nu::MeshFactory& meshes, nu::PhysicsWorld& physics, MeshPool& pool, const EnvArt& art) {
    ArenaGreybox arena;
    ScaledPhysics phys{physics, kArenaScaleV2};
    IslandShape& island = arena.island;
    const float wallZ = island.wallZ;

    // ---- Outline: noisy, north side cut flat by the wall, a straight front for the den ----------
    island.outline.reserve(kOutlinePoints);
    for (int i = 0; i < kOutlinePoints; ++i) {
        const float a = static_cast<float>(i) / static_cast<float>(kOutlinePoints) * 2.0f * kPi;
        const float r = 1.0f + 0.05f * std::sin(3.0f * a + 0.7f) + 0.035f * std::sin(7.0f * a + 2.1f) +
                        0.04f * (hash01(i, 11) - 0.5f);
        const nu::Vec2 dir{std::cos(a), std::sin(a)};
        float reach = islandReach(dir) * r;
        const float out = -glm::dot(dir, kDenFacing);
        if (out > 0.5f) { // along the den's front the edge is the line of its mouth
            const nu::Vec2 mouth = kDenMouth / kArenaScaleV2;
            const float line = glm::dot(mouth - island.center, -kDenFacing) / out;
            const float across = std::abs(toDen((island.center + dir * line) * kArenaScaleV2).x);
            reach = glm::mix(line, reach, smooth(kDenFrontHalf, kDenFrontHalf + 8.0f, across));
        }
        const nu::Vec2 p = island.center + dir * reach;
        island.outline.emplace_back(p.x, std::max(wallZ, p.y));
    }

    // ---- Edge: invisible fence (the boulders along it are buildEdgeRocks) ----------------------
    phys.surface = Surface::Invisible;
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
        phys.addBox({len * 0.5f + 0.15f, 2.0f, 0.3f}, {c.x, 2.0f, c.y}, procgen::yawQuat(std::atan2(-d.y, d.x)), true);
    }
    phys.surface = Surface::Stone;

    // ---- Wall toward Sun-Glint Vale: colliders (the kit's bays are placed below) ---------------
    const float wallFace = wallZ - kGateSetback; // wall centre line
    const float islandHalfSpan = islandHalfWidth(wallZ, island.center.y); // where the wall meets the island's edge
    const float wallHalf = (islandHalfSpan + 3.0f - 2.2f) * 0.5f; // from the gate posts past the island edge
    phys.use = BodyUse::Movement; // shots hit the stone as it is drawn, and fly out through a breach
    for (const float side : {-1.0f, 1.0f}) {
        phys.addBox({wallHalf, 3.5f, 0.35f}, {side * (2.2f + wallHalf), 3.5f, wallFace}, true);
        for (int k = 0; k < 12; ++k) { // pilasters
            phys.addBox({0.55f, 3.75f, 0.55f}, {side * (kBayWidth * (0.75f + static_cast<float>(k))), 3.75f, wallFace + 0.45f}, true);
        }
        phys.addBox({0.5f, 3.6f, 0.5f}, {side * 2.7f, 3.6f, wallFace + 0.2f}, true); // gate jambs
        for (const int k : kWindowBays) {
            arena.valeLights.push_back({{side * (0.25f + static_cast<float>(k)) * kBayWidth, 4.0f, wallZ + 1.3f}, 7.5f, {0.94f, 1.0f, 0.86f}, 2.2f});
        }
    }
    phys.use = BodyUse::All;
    arena.gateHalfExtents = {2.25f, 2.6f, 0.3f};
    arena.gateCenter = {0.0f, 2.6f, wallFace};
    arena.lights.push_back({{0.0f, 3.6f, wallZ + 0.8f}, 9.0f, {1.0f, 0.4f, 0.12f}, 3.0f});

    // ---- Behind the gate: a narrow path to the ink fall ---------------------------------------
    const float pathLen = wallZ - island.pathMin.y;
    {
        // The floor he walks on: from inside the arena (it overlaps the ground mesh, so there is
        // no seam under the gate) to past the ink fall. Its top is the walking surface, y = 0.
        const float from = wallZ + 0.8f;
        const float to = island.pathMin.y - 1.0f;
        phys.addBox({island.pathMax.x + 0.7f, 0.5f, (from - to) * 0.5f}, {0.0f, -0.5f, (from + to) * 0.5f}, true);
    }
    phys.surface = Surface::Invisible; // the path's edges and its end hold him in, nothing else
    for (const float side : {-1.0f, 1.0f}) {
        phys.addBox({0.25f, 1.5f, pathLen * 0.5f + 0.5f},
                    {side * (island.pathMax.x + 0.35f), 1.5f, (wallZ + island.pathMin.y) * 0.5f}, true);
    }
    phys.addBox({2.6f, 2.0f, 0.3f}, {0.0f, 2.0f, island.pathMin.y - 0.4f}, true);
    phys.surface = Surface::Stone;

    // ---- The shore, the causeway and the outskirts: the world runs on into the mist ------------
    {
        SceneBuilder land(kArenaScaleV2);
        buildOutskirts(land[EnvMat::Mud], island);
        // Shots that fly past the edge land on the outskirts instead of passing through the hills.
        std::vector<nu::Vec3> collision;
        collision.reserve(land[EnvMat::Mud].verts.size());
        for (const nu::Vertex& v : land[EnvMat::Mud].verts) {
            collision.push_back(v.position * kArenaScaleV2);
        }
        physics.setUserData(physics.addMesh(collision, land[EnvMat::Mud].indices), surfaceUserData(Surface::Stone));
        art.upload(meshes, land, pool, arena.land, false);

        SceneBuilder rocks(kArenaScaleV2);
        buildEdgeRocks(rocks, art, island);
        buildShore(rocks, art, island);
        SceneBuilder ruins(kArenaScaleV2);
        buildDistantRuins(ruins, art, island);
        const SceneBuilder rocksBeyond = takeBeyond(rocks, wallFace);
        const SceneBuilder ruinsBeyond = takeBeyond(ruins, wallFace);
        buildGateSlot(rocks, island); // it lies across the threshold: seen from both sides
        SceneBuilder path(kArenaScaleV2);
        phys.use = BodyUse::Movement; // shots hit the crags themselves
        for (const nu::Vec4& crag : buildExitPath(path, art, island)) {
            phys.addBox(nu::Vec3{crag.w * 0.62f}, nu::Vec3{crag}, true);
        }
        phys.use = BodyUse::All;
        art.upload(meshes, rocks, pool, arena.draws);
        art.upload(meshes, ruins, pool, arena.draws, false);
        art.upload(meshes, path, pool, arena.beyond);
        art.upload(meshes, rocksBeyond, pool, arena.beyond);
        art.upload(meshes, ruinsBeyond, pool, arena.beyond, false);
        for (const SceneBuilder* scene : std::initializer_list<const SceneBuilder*>{&rocks, &ruins, &path, &rocksBeyond, &ruinsBeyond}) {
            addShotBodies(*scene, kArenaScaleV2, physics);
        }
    }
    // Inkin: one still, black sheet to the horizon. It starts at the island's edge (the land
    // above it hides it inland), so it never fills a sunken court.
    {
        MeshBuilder inkin;
        const nu::Vec3 ink{0.006f, 0.007f, 0.009f};
        const size_t n = island.outline.size();
        for (size_t i = 0; i < n; ++i) {
            nu::Vec2 a = island.outline[i];
            nu::Vec2 b = island.outline[(i + 1) % n];
            const nu::Vec2 farA = island.center + glm::normalize(a - island.center) * 330.0f;
            const nu::Vec2 farB = island.center + glm::normalize(b - island.center) * 330.0f;
            const float y = kInkWaterLevel;
            for (nu::Vec2* p : {&a, &b}) { // it starts behind the gate's slot, not across it
                if (std::abs(p->x) < 4.2f && p->y < wallZ + 0.05f) {
                    p->y = wallZ - 1.0f;
                }
            }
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
        nu::DrawItem d;
        d.mesh = pool.add(meshes, inkin);
        d.material.baseColor = {1.0f, 1.0f, 1.0f, 1.0f};
        d.material.roughness = 0.05f;
        d.material.metallic = 0.6f;
        d.material.mapFlags = nu::kMapWater;
        d.castShadow = false;
        arena.land.push_back(d);
    }
    {
        MeshBuilder fall;
        fall.unit = kArenaScaleV2;
        buildInkFall(fall);
        MeshBuilder churn;
        churn.unit = kArenaScaleV2;
        buildInkChurn(churn);
        MeshBuilder seep;
        seep.unit = kArenaScaleV2;
        buildInkSeep(seep, island);
        for (nu::Vertex& v : seep.verts) {
            v.position.z -= island.fallZ;
        }
        std::vector<nu::Vec3> curtain;
        for (const nu::Vertex& v : fall.verts) {
            curtain.push_back(v.position);
        }
        const nu::Vec3 at{0.0f, 0.0f, island.fallZ};
        physics.setUserData(physics.addMesh(nu::PhysicsWorld::buildMesh(curtain, fall.indices), at * kArenaScaleV2,
                                            nu::Quat{1.0f, 0.0f, 0.0f, 0.0f}, kArenaScaleV2, false),
                            surfaceUserData(Surface::Ink, BodyUse::Shots));
        // Blended draws go back to front by their origins: the churn a touch behind the curtain.
        for (const auto& [mesh, back] : {std::pair{&churn, 0.3f}, std::pair{&seep, 0.1f}, std::pair{&fall, 0.0f}}) {
            for (nu::Vertex& v : mesh->verts) {
                v.position.z += back;
            }
            nu::DrawItem d;
            d.mesh = pool.add(meshes, *mesh);
            d.transform = glm::translate(nu::Mat4{1.0f}, at - nu::Vec3{0.0f, 0.0f, back});
            d.material.baseColor = {1.0f, 1.0f, 1.0f, 0.97f};
            d.material.mapFlags = nu::kMapInkFall;
            d.blend = nu::BlendMode::Alpha;
            d.castShadow = false;
            arena.beyond.push_back(d);
        }
        arena.beyondLights.push_back({at + nu::Vec3{0.0f, 2.2f, 2.6f}, 11.0f, {0.50f, 0.60f, 0.78f}, 3.0f}); // what the spray catches
    }

    scaleArena(arena, kArenaScaleV2);

    // ---- The wall itself, from the kit (metres) -------------------------------------------------
    const float bay = kBayWidth * kArenaScaleV2;
    const float faceZ = wallFace * kArenaScaleV2;
    const auto place = [&](const char* piece, float x, float yaw = 0.0f, bool shadow = true) {
        art.append(piece, trs({x, 0.0f, faceZ}, yaw, nu::Vec3{1.0f}), arena.draws, nu::Vec4{0.0f}, shadow);
        art.addShotBodies(piece, {x, 0.0f, faceZ}, procgen::yawQuat(yaw), 1.0f, physics);
    };
    place("gatewall", 0.0f);
    for (const float side : {-1.0f, 1.0f}) {
        const int left = side < 0.0f ? 1 : 0;
        for (int k = 0; k < 12; ++k) { // on past the island, until the mist takes it
            const bool close = k < 6; // he can walk up to these
            static constexpr const char* kPiers[] = {"pilaster_0", "pilaster_1", "pilaster_2"};
            place(close ? kPiers[(k * 2 + left) % 3] : "pier_far", side * (0.75f + static_cast<float>(k)) * bay, 0.0f, close);
            if (k == 0) {
                continue; // the gate's own bay
            }
            const bool windows = std::find(std::begin(kWindowBays), std::end(kWindowBays), k) != std::end(kWindowBays);
            const char* const piece = windows ? ((left != 0) == (k == 1) ? "window_0" : "window_1")
                                      : close ? ((k + left) % 2 == 0 ? "bay_0" : "bay_1")
                                             : ((k + left) % 2 == 0 ? "bay_far_0" : "bay_far_1");
            place(piece, side * (0.25f + static_cast<float>(k)) * bay, 0.0f, close);
        }
        // Windows with bars: Sun-Glint Vale lies behind them (vale.hpp).
        for (const int k : kWindowBays) {
            for (const float half : {-1.32f, 1.32f}) {
                const nu::Vec3 at{side * (0.25f + static_cast<float>(k)) * bay + half, 4.6f, faceZ};
                arena.windows.push_back(at + nu::Vec3{0.0f, 0.0f, 0.2f});
                // The bars are too close for a fireball.
                physics.setUserData(physics.addBox({0.6f, 0.95f, 0.05f}, at, true), surfaceUserData(Surface::Iron, BodyUse::Shots));
            }
        }
    }
    buildDen(arena, meshes, physics, pool, art);

    const nu::Mat4 gateAt = glm::translate(nu::Mat4{1.0f}, arena.gateCenter);
    art.append("gate_leaf", gateAt, arena.gate);
    art.append("gate_runes", gateAt, arena.gateRunes, {4.0f, 1.1f, 0.2f, 1.0f}, false);

    NU_LOG_INFO("Arena I: island ({} outline pts), wall + gate, path, shore; {} static draws", island.outline.size(),
                arena.draws.size());
    return arena;
}

} // namespace nine
