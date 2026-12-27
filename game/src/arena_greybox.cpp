#include "arena_greybox.hpp"

#include "map_data.hpp"
#include "arena_dressing.hpp"
#include "bridge_chain.hpp"
#include "den_chains.hpp"
#include "procgen.hpp"
#include "surface.hpp"

#include "nu/core/log.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace nine {
namespace {

using procgen::hash01;
using procgen::trs;

constexpr float kPi = 3.14159265f;
constexpr float kCourtHalfWidth = 37.4f; ///< Of the court, along the wall.
constexpr float kBayWidth = 5.8f; ///< The wall kit's bays, 7.54 m, in v1 units.
constexpr int kWindowBays[] = {1, 3}; ///< Bays (counted from the gate) with barred windows.
constexpr float kWheelHeight = 11.3f; ///< Middle of the wheel window over the gate (m): ROSE_Y in kit.py.
constexpr float kWheelRadius = 2.0f;  ///< ROSE_R there, and a little more.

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
    arena.island = arena.island.scaled(s);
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

/// Where the twins start the hunt, from the middle of the mouth: out to the side, and forward. In their gait the axes trail
/// 4.3 m to the side, so behind the black at the end of the scene they change places: away from each other, past the braziers.
constexpr nu::Vec2 kHuntFrom{2.4f, 6.6f};

/// The Wardens' den: the bluff from the kit, what stops him at its mouth, and the dark inside.
void buildDen(ArenaGreybox& arena, nu::MeshFactory& meshes, nu::PhysicsWorld& physics, MeshPool& pool, const EnvArt& art) {
    WardenDen& den = arena.den;
    den.mouth = {kDenMouth.x, 0.0f, kDenMouth.y};
    den.facing = {kDenFacing.x, 0.0f, kDenFacing.y};
    den.yaw = std::atan2(kDenFacing.x, kDenFacing.y);
    const nu::Quat turn = procgen::yawQuat(den.yaw);
    const auto at = [&](const nu::Vec3& local) { return den.mouth + turn * (local * kDenScale); }; // z: out of the mouth
    for (size_t k = 0; k < 2; ++k) {
        den.outside[k] = den.mouth + turn * nu::Vec3{-twinSide(k == 1) * kHuntFrom.x, 0.0f, kHuntFrom.y};
    }

    const nu::Mat4 place = trs(den.mouth, den.yaw, nu::Vec3{kDenScale});
    art.append("den", place, arena.draws);
    art.append("den_link", nu::Mat4{1.0f}, den.link);
    art.addShotBodies("den", den.mouth, turn, kDenScale, physics);

    // Nobody gets in: one solid block fills the mouth from jamb to jamb and stands higher than anyone can
    // climb. It ends in front of the chains, so the camera never sits among them. Shots fly on into the dark.
    const uint64_t shut = surfaceUserData(Surface::Stone, BodyUse::Movement);
    physics.setUserData(physics.addBox({kDenFrontHalf, 6.0f * kDenScale, 3.5f * kDenScale}, at({0.0f, 6.0f, -2.9f}), turn, true), shut);
    // The dark swallows them, as ink does: no scorch glows in there to show how deep it is.
    physics.setUserData(physics.addBox(nu::Vec3{5.0f, 4.0f, 0.2f} * kDenScale, at({0.0f, 4.0f, -5.4f}), turn, true), surfaceUserData(Surface::Dark, BodyUse::Shots));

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

ArenaGreybox buildArenaOneGreybox(nu::MeshFactory& meshes, nu::PhysicsWorld& physics, MeshPool& pool, const EnvArt& art,
                                  const ArenaMap& map) {
    ArenaGreybox arena;
    ScaledPhysics phys{physics, kArenaScaleV2};
    IslandShape& island = arena.island;
    const float wallZ = island.wallZ;

    // ---- The ground (level_ground.hpp), seen in v1 units --------------------------------------
    const std::vector<GroundShape> court = defaultGround();
    island.field = buildGroundField(map.ground.empty() ? court : map.ground, true);
    island.unit = kArenaScaleV2;
    for (const TollLine& line : tollLines(map)) {
        island.chains.push_back(line.chain);
    }
    const nu::Vec2 landing = nu::Vec2{map.spawnPoint.x, map.spawnPoint.z} / kArenaScaleV2;

    // ---- Edge: invisible fence (the boulders along it are buildEdgeRocks) ----------------------
    phys.surface = Surface::Invisible;
    for (const GroundEdge& e : island.walkEdges()) {
        if (e.a.y <= wallZ + 0.05f && e.b.y <= wallZ + 0.05f) {
            continue; // under the wall
        }
        const nu::Vec2 d = e.b - e.a;
        const nu::Vec2 c = (e.a + e.b) * 0.5f + e.out * 0.3f;
        const float low = std::min(island.height(e.a), island.height(e.b)) - 1.5f;
        const float high = std::max(island.height(e.a), island.height(e.b)) + 8.0f; // over the highest terrace beside it
        phys.addBox({glm::length(d) * 0.5f + 0.15f, (high - low) * 0.5f, 0.3f}, {c.x, (high + low) * 0.5f, c.y}, procgen::yawQuat(std::atan2(-d.y, d.x)), true);
    }
    phys.surface = Surface::Stone;
    for (const GroundShape& g : map.ground) { // what he walks on over a bridge; its stones are a Bridge object
        if (g.kind != GroundKind::Bridge) {
            continue;
        }
        const nu::Vec3 along = g.to - g.position;
        const float length = glm::length(along);
        const nu::Quat turn = procgen::yawQuat(std::atan2(along.x, along.z)) * glm::angleAxis(-std::asin(along.y / length), nu::Vec3{1.0f, 0.0f, 0.0f});
        physics.setUserData(physics.addBox({g.size.x * 0.5f, 0.4f, length * 0.5f + 0.3f}, (g.position + g.to) * 0.5f + turn * nu::Vec3{0.0f, -0.4f, 0.0f}, turn, true),
                            surfaceUserData(Surface::Stone, BodyUse::Movement));
    }

    // ---- Wall toward Sun-Glint Vale: colliders (the kit's bays are placed below) ---------------
    const float wallFace = wallZ - kGateSetback; // wall centre line
    const float wallHalf = (kCourtHalfWidth + 3.0f - 2.2f) * 0.5f; // from the gate posts past the court's edge
    phys.use = BodyUse::Movement; // shots hit the stone as it is drawn, and fly out through a breach
    for (const float side : {-1.0f, 1.0f}) {
        phys.addBox({wallHalf, 6.6f, 0.35f}, {side * (2.2f + wallHalf), 6.6f, wallFace}, true);
        for (int k = 0; k < 12; ++k) { // pilasters
            phys.addBox({0.55f, 6.6f, 0.55f}, {side * (kBayWidth * (0.75f + static_cast<float>(k))), 6.6f, wallFace + 0.45f}, true);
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
        buildOutskirts(land, island, map.objects);
        // Shots that fly past the edge land on the outskirts instead of passing through the hills.
        for (const EnvMat mat : {EnvMat::Mud, EnvMat::Rock}) {
            std::vector<nu::Vec3> collision;
            collision.reserve(land[mat].verts.size());
            for (const nu::Vertex& v : land[mat].verts) {
                collision.push_back(v.position * kArenaScaleV2);
            }
            if (!collision.empty()) {
                physics.setUserData(physics.addMesh(collision, land[mat].indices), surfaceUserData(Surface::Stone));
            }
        }
        art.upload(meshes, land, pool, arena.land);

        SceneBuilder rocks(kArenaScaleV2);
        buildEdgeRocks(rocks, art, island, landing, map.objects);
        buildShore(rocks, art, island, landing);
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
            addShotBodies(*scene, kArenaScaleV2, physics, nullptr, scene == &rocks ? BodyUse::Backdrop : BodyUse::Shots);
        }
    }
    // Inkin: one still, black sheet to the horizon. It is left out well inside the ground, so it never
    // fills a sunken court.
    {
        MeshBuilder inkin;
        nu::Vec2 lo;
        nu::Vec2 hi;
        island.bounds(lo, hi);
        const auto lines = [](float from, float to, std::initializer_list<float> exact) {
            std::vector<float> out{from - 330.0f, from - 120.0f, from - 40.0f};
            for (float at = from - 12.0f; at < to + 12.0f; at += 3.0f) {
                out.push_back(at);
            }
            out.insert(out.end(), {to + 12.0f, to + 40.0f, to + 120.0f, to + 330.0f});
            out.insert(out.end(), exact);
            std::sort(out.begin(), out.end());
            return out;
        };
        const std::vector<float> xs = lines(lo.x, hi.x, {-4.2f, 4.2f});
        const std::vector<float> zs = lines(lo.y, hi.y, {wallZ, wallZ - 1.0f});
        for (size_t j = 0; j + 1 < zs.size(); ++j) {
            for (size_t i = 0; i + 1 < xs.size(); ++i) {
                const nu::Vec2 mid{(xs[i] + xs[i + 1]) * 0.5f, (zs[j] + zs[j + 1]) * 0.5f};
                const bool slot = std::abs(mid.x) < 4.2f && mid.y < wallZ && mid.y > wallZ - 1.0f; // the gate goes down there
                if (slot || island.landDistance(mid) > 2.3f || xs[i + 1] - xs[i] < 1.0e-3f || zs[j + 1] - zs[j] < 1.0e-3f) {
                    continue;
                }
                // A hole has its own ink, far below: that reaches in under its sides, Inkin's stops short of them.
                float in = island.sink(mid);
                for (const nu::Vec2 c : {nu::Vec2{xs[i], zs[j]}, nu::Vec2{xs[i + 1], zs[j]}, nu::Vec2{xs[i], zs[j + 1]}, nu::Vec2{xs[i + 1], zs[j + 1]}}) {
                    in = std::max(in, island.sink(c));
                }
                const float y = in > -0.3f ? island.field->sinkInk / kArenaScaleV2 : kInkWaterLevel;
                inkin.quad({xs[i], y, zs[j + 1]}, {xs[i + 1], y, zs[j + 1]}, {xs[i + 1], y, zs[j]}, {xs[i], y, zs[j]}, nu::Vec3{1.0f});
            }
        }
        nu::DrawItem d;
        d.mesh = pool.add(meshes, inkin);
        d.material.baseColor = nu::Vec4{1.0f};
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
            d.material.baseColor = nu::Vec4{1.0f};
            d.material.mapFlags = nu::kMapInkFall;
            d.blend = nu::BlendMode::Alpha;
            d.castShadow = false;
            arena.beyond.push_back(d);
        }
        arena.beyondLights.push_back({at + nu::Vec3{0.0f, 3.0f, 5.0f}, 14.0f, {0.54f, 0.60f, 0.68f}, 3.0f}); // what the spray catches
    }

    scaleArena(arena, kArenaScaleV2);

    // ---- The wall itself, from the kit (metres) -------------------------------------------------
    const float bay = kBayWidth * kArenaScaleV2;
    const float faceZ = wallFace * kArenaScaleV2;
    const auto place = [&](const std::string& piece, float x, float yaw = 0.0f, bool shadow = true) {
        art.append(piece, trs({x, 0.0f, faceZ}, yaw, nu::Vec3{1.0f}), arena.draws, nu::Vec4{0.0f}, shadow);
        art.addShotBodies(piece, {x, 0.0f, faceZ}, procgen::yawQuat(yaw), 1.0f, physics);
    };
    // The upper storey throws no shadow: the sun stands low behind the wall, and the whole court would lie in it.
    place("gatewall", 0.0f);
    place("gatewall_up", 0.0f, 0.0f, false);
    arena.openings = {{-3.4f, 3.4f, 0.0f, 7.1f}, {-kWheelRadius, kWheelRadius, kWheelHeight - kWheelRadius, kWheelHeight + kWheelRadius}};
    arena.windows.push_back({0.0f, kWheelHeight, faceZ + 0.2f});
    for (const float side : {-1.0f, 1.0f}) {
        const int left = side < 0.0f ? 1 : 0;
        for (int k = 0; k < 12; ++k) { // on past the island, until the mist takes it
            const bool close = k < 6; // he can walk up to these
            const auto wall = [&](const std::string& piece, const std::string& upper, float x) {
                place(piece, x, 0.0f, close);
                if (close) { // the far pieces are one from top to bottom
                    place(upper, x, 0.0f, false);
                }
            };
            const std::string pier = std::to_string((k * 2 + left) % 3);
            wall(close ? "pilaster_" + pier : "pier_far", "pilaster_up_" + pier, side * (0.75f + static_cast<float>(k)) * bay);
            if (k == 0) {
                continue; // the gate's own bay
            }
            const bool windows = std::find(std::begin(kWindowBays), std::end(kWindowBays), k) != std::end(kWindowBays);
            const std::string number = (windows ? (left != 0) == (k == 1) : (k + left) % 2 == 0) ? "0" : "1";
            const std::string kind = windows ? "window_" : close ? "bay_" : "bay_far_";
            wall(kind + number, kind + "up_" + number, side * (0.25f + static_cast<float>(k)) * bay);
        }
        // Windows with bars: Sun-Glint Vale lies behind them (vale.hpp).
        for (const int k : kWindowBays) {
            for (const float half : {-1.32f, 1.32f}) {
                const nu::Vec3 at{side * (0.25f + static_cast<float>(k)) * bay + half, 4.6f, faceZ};
                arena.windows.push_back(at + nu::Vec3{0.0f, 0.0f, 0.2f});
                arena.openings.push_back({at.x - 0.80f, at.x + 0.80f, at.y - 1.10f, at.y + 1.25f});
                // The bars are too close for a fireball.
                physics.setUserData(physics.addBox({0.6f, 0.95f, 0.05f}, at, true), surfaceUserData(Surface::Iron, BodyUse::Shots));
            }
            // And a tall one over each pair, in the upper storey.
            const nu::Vec3 high{side * (0.25f + static_cast<float>(k)) * bay, 11.0f, faceZ};
            arena.windows.push_back(high + nu::Vec3{0.0f, 0.0f, 0.2f});
            arena.openings.push_back({high.x - 0.95f, high.x + 0.95f, high.y - 1.55f, high.y + 1.65f});
            physics.setUserData(physics.addBox({0.75f, 1.4f, 0.05f}, high, true), surfaceUserData(Surface::Iron, BodyUse::Shots));
        }
    }
    buildDen(arena, meshes, physics, pool, art);

    const nu::Mat4 gateAt = glm::translate(nu::Mat4{1.0f}, arena.gateCenter);
    art.append("gate_leaf", gateAt, arena.gate);
    art.append("gate_runes", gateAt, arena.gateRunes, {4.0f, 1.1f, 0.2f, 1.0f}, false);

    NU_LOG_INFO("Arena I: ground, wall + gate, path, shore; {} static draws", arena.draws.size());
    return arena;
}

} // namespace nine
