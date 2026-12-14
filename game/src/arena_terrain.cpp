// Arena I ground and terrain pieces (PLAYTEST #2): the island ground as a grid that dips into
// basins, the paving / puddles / veins / pebbles lying on it, and the terraces, ramps, stairs
// and basin walls. Ground dressing is authored in v1 units like arena_dressing.cpp and scaled
// by kArenaScaleV2; the ground grid and the pieces are built in world units (the map's units).
#include "arena_terrain.hpp"

#include "arena_dressing.hpp"
#include "procgen.hpp"

#include "nu/core/log.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

using procgen::hash01;
using procgen::range;

constexpr float kPi = 3.14159265f;

[[nodiscard]] float smooth(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

[[nodiscard]] nu::Vec3 lerp3(const nu::Vec3& a, const nu::Vec3& b, float t) {
    return a + (b - a) * std::clamp(t, 0.0f, 1.0f);
}

/// Ash ground colour (v1 units): scorched patches, pale dust, ink-stained toward the southern shore.
[[nodiscard]] nu::Vec3 groundColor(float x, float z, const IslandShape& islandV1) {
    const int cell = static_cast<int>(std::floor(x * 1.7f)) * 7919 + static_cast<int>(std::floor(z * 1.7f));
    const float n = 0.5f + 0.25f * std::sin(x * 0.31f + z * 0.17f) + 0.2f * std::sin(x * 0.11f - z * 0.29f + 1.3f) +
                    0.15f * (hash01(cell, 3) - 0.5f);
    const nu::Vec3 scorched{0.07f, 0.072f, 0.075f}; // wet dark stone
    const nu::Vec3 ash{0.15f, 0.155f, 0.155f};
    const nu::Vec3 dust{0.22f, 0.22f, 0.21f};
    nu::Vec3 c = lerp3(scorched, ash, smooth(0.25f, 0.5f, n));
    c = lerp3(c, dust, smooth(0.72f, 0.95f, n));
    const float shore = smooth(islandV1.center.y + 0.6f * kIslandRadiusZ, islandV1.center.y + kIslandRadiusZ, z);
    return lerp3(c, nu::Vec3{0.05f, 0.055f, 0.06f}, shore); // ink-wet toward the shore
}

[[nodiscard]] nu::Vec3 stoneTone(int seed, int salt, float lo, float hi) {
    const float t = range(seed, salt, lo, hi);
    return {t * 0.97f, t * 0.985f, t}; // grey limestone, cold in the mist
}

/// Box in a piece's local frame (x across, z along, y absolute height), yawed into the world.
struct PieceWriter {
    MeshBuilder& out;
    const TerrainPiece& piece;

    void box(const nu::Vec3& localCenter, const nu::Vec3& size, const nu::Vec3& color, float extraYaw = 0.0f,
             float pitch = 0.0f) {
        const nu::Vec2 c = piece.toWorld({localCenter.x, localCenter.z});
        nu::Mat4 m = glm::translate(nu::Mat4{1.0f}, nu::Vec3{c.x, localCenter.y, c.y}) *
                     glm::rotate(nu::Mat4{1.0f}, piece.yaw + extraYaw, nu::Vec3{0.0f, 1.0f, 0.0f});
        if (pitch != 0.0f) {
            m = m * glm::rotate(nu::Mat4{1.0f}, pitch, nu::Vec3{1.0f, 0.0f, 0.0f});
        }
        out.box(m * glm::scale(nu::Mat4{1.0f}, size), color);
    }

    [[nodiscard]] nu::Vec3 world(float x, float y, float z) const {
        const nu::Vec2 c = piece.toWorld({x, z});
        return {c.x, y, c.y};
    }
};

/// A row of coping blocks along one top edge, from local `a` to `b` (x, z), top at `top`.
void copingRow(PieceWriter& w, nu::Vec2 a, nu::Vec2 b, nu::Vec2 inward, float top, bool broken, int seed) {
    const nu::Vec2 d = b - a;
    const float len = glm::length(d);
    if (len < 0.2f) {
        return;
    }
    const nu::Vec2 dir = d / len;
    const float yaw = std::atan2(-dir.y, dir.x); // block length along the edge
    float at = 0.0f;
    int k = 0;
    while (at < len - 0.05f) {
        const int id = seed + k++;
        const float blockLen = std::min(len - at, range(id, 1, 1.0f, 1.6f));
        if (!(broken && hash01(id, 2) < 0.22f)) {
            const nu::Vec2 mid = a + dir * (at + blockLen * 0.5f) + inward * 0.21f; // 0.1 proud of the wall
            const float h = range(id, 3, 0.26f, 0.32f);
            const float drop = broken ? range(id, 4, 0.0f, 0.05f) : 0.0f;
            w.box({mid.x, top + 0.03f - h * 0.5f - drop, mid.y}, {blockLen - 0.05f, h, 0.62f},
                  stoneTone(id, 5, 0.2f, 0.27f), yaw + range(id, 6, -0.015f, 0.015f));
        }
        at += blockLen;
    }
}

void buildTerrace(PieceWriter& w, const TerrainPiece& p, int seed) {
    const float top = p.base + p.size.y;
    const float bottom = p.base - 0.6f;
    const float hw = p.size.x * 0.5f;
    const float hd = p.size.z * 0.5f;
    const bool broken = p.variant == 1;

    // Retaining walls: one dressed mass, a plinth course and string courses every ~1.3 m.
    w.box({0.0f, (bottom + top - 0.12f) * 0.5f, 0.0f}, {p.size.x, top - 0.12f - bottom, p.size.z},
          stoneTone(seed, 10, 0.15f, 0.18f));
    w.box({0.0f, p.base + 0.15f, 0.0f}, {p.size.x + 0.24f, 0.5f, p.size.z + 0.24f}, stoneTone(seed, 11, 0.11f, 0.13f));
    for (float y = p.base + 1.3f; y < top - 0.6f; y += 1.3f) {
        w.box({0.0f, y, 0.0f}, {p.size.x + 0.06f, 0.1f, p.size.z + 0.06f}, stoneTone(seed + static_cast<int>(y * 10.0f), 12, 0.2f, 0.24f));
    }

    // Paved top inside the coping.
    constexpr float kInset = 0.55f;
    int row = 0;
    for (float z = -hd + kInset; z < hd - kInset - 0.1f; ++row) {
        const float depth = std::min(hd - kInset - z, range(seed + row, 20, 0.8f, 1.3f));
        float x = -hw + kInset;
        int col = 0;
        while (x < hw - kInset - 0.1f) {
            const int id = seed + row * 37 + col++;
            const float width = std::min(hw - kInset - x, range(id, 21, 0.8f, 1.5f));
            float tone = range(id, 22, 0.13f, 0.2f);
            if (broken && hash01(id, 23) < 0.15f) {
                tone *= 0.6f; // cracked, ash-filled
            }
            w.box({x + width * 0.5f, top - 0.05f + range(id, 24, 0.0f, 0.012f), z + depth * 0.5f},
                  {width - 0.06f, 0.12f, depth - 0.06f}, {tone * 0.96f, tone * 0.99f, tone});
            x += width;
        }
        z += depth;
    }

    // Coping along the four edges (corners belong to the x-runs).
    copingRow(w, {-hw - 0.1f, -hd}, {hw + 0.1f, -hd}, {0.0f, 1.0f}, top, broken, seed + 100);
    copingRow(w, {-hw - 0.1f, hd}, {hw + 0.1f, hd}, {0.0f, -1.0f}, top, broken, seed + 200);
    copingRow(w, {-hw, -hd + 0.52f}, {-hw, hd - 0.52f}, {1.0f, 0.0f}, top, broken, seed + 300);
    copingRow(w, {hw, -hd + 0.52f}, {hw, hd - 0.52f}, {-1.0f, 0.0f}, top, broken, seed + 400);
    for (const nu::Vec2& corner : {nu::Vec2{-1.0f, -1.0f}, nu::Vec2{1.0f, -1.0f}, nu::Vec2{-1.0f, 1.0f}, nu::Vec2{1.0f, 1.0f}}) {
        // Corner piers: a little proud of the walls, the way the reference's terrace ends are.
        w.box({corner.x * (hw - 0.25f), (bottom + top + 0.08f) * 0.5f, corner.y * (hd - 0.25f)},
              {0.75f, top + 0.08f - bottom, 0.75f}, stoneTone(seed + static_cast<int>(corner.x * 3 + corner.y), 13, 0.17f, 0.21f));
    }

    if (broken) { // fallen blocks at the foot of the walls
        for (int k = 0; k < 6; ++k) {
            const int id = seed + 500 + k;
            const float along = range(id, 30, -1.0f, 1.0f);
            const int side = static_cast<int>(hash01(id, 31) * 4.0f);
            const float out = range(id, 32, 0.5f, 1.4f);
            nu::Vec2 at = side == 0   ? nu::Vec2{along * hw, -hd - out}
                          : side == 1 ? nu::Vec2{along * hw, hd + out}
                          : side == 2 ? nu::Vec2{-hw - out, along * hd}
                                      : nu::Vec2{hw + out, along * hd};
            const float s = range(id, 33, 0.35f, 0.75f);
            w.box({at.x, p.base + s * 0.35f, at.y}, {s * 1.3f, s * 0.8f, s}, stoneTone(id, 34, 0.15f, 0.22f),
                  range(id, 35, 0.0f, kPi), range(id, 36, -0.15f, 0.15f));
        }
    }
}

void buildRamp(PieceWriter& w, const TerrainPiece& p, int seed) {
    const float hw = p.size.x * 0.5f;
    const float hl = p.size.z * 0.5f;
    const float low = p.lowTop();
    const float high = p.highTop();
    const float floor = p.base - 0.3f;
    const nu::Vec3 side = stoneTone(seed, 40, 0.14f, 0.17f);
    const nu::Vec3 deck = stoneTone(seed, 41, 0.17f, 0.21f);
    // Solid wedge: sloped deck, two sides, the tall back and the low front.
    const nu::Vec3 fl = w.world(-hw, low, -hl);
    const nu::Vec3 fr = w.world(hw, low, -hl);
    const nu::Vec3 bl = w.world(-hw, high, hl);
    const nu::Vec3 br = w.world(hw, high, hl);
    const nu::Vec3 flB = w.world(-hw, floor, -hl);
    const nu::Vec3 frB = w.world(hw, floor, -hl);
    const nu::Vec3 blB = w.world(-hw, floor, hl);
    const nu::Vec3 brB = w.world(hw, floor, hl);
    w.out.quad(fl, bl, br, fr, deck);   // deck (faces up)
    w.out.quad(flB, blB, bl, fl, side); // -x side
    w.out.quad(frB, fr, br, brB, side); // +x side
    w.out.quad(blB, brB, br, bl, side); // back
    w.out.quad(flB, fl, fr, frB, side); // front lip

    // Cobbled bands across the slope and a curb along each edge.
    const float slope = std::atan2(p.size.y, p.size.z);
    const float length = std::sqrt(p.size.z * p.size.z + p.size.y * p.size.y);
    int k = 0;
    for (float t = 0.6f; t < length - 0.3f; t += 0.95f, ++k) {
        const float u = t / length;
        const float z = -hl + u * p.size.z;
        const float y = low + u * p.size.y;
        w.box({0.0f, y, z}, {p.size.x - 0.5f, 0.06f, 0.28f}, stoneTone(seed + k, 42, 0.1f, 0.13f), 0.0f, -slope);
    }
    for (const float sx : {-1.0f, 1.0f}) {
        w.box({sx * (hw - 0.15f), (low + high) * 0.5f + 0.02f, 0.0f}, {0.3f, 0.08f, length}, stoneTone(seed, 43, 0.2f, 0.24f),
              0.0f, -slope);
    }
}

void buildStairs(PieceWriter& w, const TerrainPiece& p, int seed) {
    const float hw = p.size.x * 0.5f;
    const float hl = p.size.z * 0.5f;
    const int steps = p.stepCount();
    const float riser = p.riser();
    const float tread = p.size.z / static_cast<float>(steps);
    const float floor = p.base - 0.3f;
    const bool broken = p.variant == 1;
    for (int k = 0; k < steps; ++k) {
        const float front = -hl + static_cast<float>(k) * tread;
        const float top = p.base + static_cast<float>(k + 1) * riser;
        // Each step is a few blocks across; broken flights have worn, sunk and missing edges.
        float x = -hw;
        int b = 0;
        while (x < hw - 0.05f) {
            const int id = seed + k * 17 + b++;
            const float width = std::min(hw - x, range(id, 50, 0.8f, 1.5f));
            float blockTop = top;
            float nose = 0.0f;
            if (broken && hash01(id, 51) < 0.35f) {
                blockTop -= range(id, 52, 0.04f, 0.12f);
                nose = range(id, 53, 0.05f, 0.18f); // chipped front edge
            }
            const float zFront = front + nose;
            w.box({x + width * 0.5f, (floor + blockTop) * 0.5f, (zFront + hl) * 0.5f},
                  {width - 0.03f, blockTop - floor, hl - zFront}, stoneTone(id, 54, 0.15f, 0.22f),
                  broken ? range(id, 55, -0.02f, 0.02f) : 0.0f);
            x += width;
        }
    }
}

void buildBasin(PieceWriter& w, const TerrainPiece& p, const Terrain& terrain, int seed) {
    const float hw = p.size.x * 0.5f;
    const float hd = p.size.z * 0.5f;
    const float floorY = -p.size.y;
    constexpr float kThick = 0.5f;
    constexpr float kSegment = 1.25f;
    // Is this stretch of rim the head of a ramp or stairs leading down? Then leave it open.
    const auto opening = [&](nu::Vec2 localInside) {
        const nu::Vec2 at = p.toWorld(localInside);
        for (const TerrainPiece& other : terrain.pieces()) {
            if ((other.kind == MapObjectKind::Ramp || other.kind == MapObjectKind::Stairs) && other.contains(at, 0.15f)) {
                return true;
            }
        }
        return false;
    };
    struct Side {
        nu::Vec2 a;
        nu::Vec2 b;
        nu::Vec2 inward;
    };
    const Side sides[4] = {{{-hw, -hd}, {hw, -hd}, {0.0f, 1.0f}},
                           {{-hw, hd}, {hw, hd}, {0.0f, -1.0f}},
                           {{-hw, -hd + kThick}, {-hw, hd - kThick}, {1.0f, 0.0f}},
                           {{hw, -hd + kThick}, {hw, hd - kThick}, {-1.0f, 0.0f}}};
    int k = 0;
    for (const Side& s : sides) {
        const nu::Vec2 d = s.b - s.a;
        const float len = glm::length(d);
        const nu::Vec2 dir = d / std::max(len, 1.0e-4f);
        const float yaw = std::atan2(-dir.y, dir.x);
        const int count = std::max(1, static_cast<int>(std::round(len / kSegment)));
        const float segLen = len / static_cast<float>(count);
        for (int i = 0; i < count; ++i, ++k) {
            const nu::Vec2 mid = s.a + dir * ((static_cast<float>(i) + 0.5f) * segLen) + s.inward * (kThick * 0.5f);
            if (opening(mid + s.inward * 0.3f)) {
                continue;
            }
            const int id = seed + k;
            const float wallTop = -0.05f;
            w.box({mid.x, (floorY - 0.15f + wallTop) * 0.5f, mid.y}, {segLen - 0.04f, wallTop - floorY + 0.15f, kThick},
                  stoneTone(id, 61, 0.11f, 0.15f), yaw);
            if (p.variant == 1 && hash01(id, 60) < 0.2f) {
                continue; // the coping stone has gone
            }
            // Coping flush with the ground, a little proud of the rim on the basin side.
            w.box({mid.x + s.inward.x * 0.05f, -0.02f, mid.y + s.inward.y * 0.05f}, {segLen - 0.06f, 0.12f, kThick + 0.12f},
                  stoneTone(id, 62, 0.18f, 0.23f), yaw + range(id, 63, -0.02f, 0.02f));
        }
    }
}

} // namespace

void buildTerrainPiece(MeshBuilder& out, const TerrainPiece& piece, const Terrain& terrain) {
    PieceWriter w{out, piece};
    const int seed = static_cast<int>(std::floor(piece.center.x * 7.0f)) * 92821 +
                     static_cast<int>(std::floor(piece.center.y * 7.0f)) * 68917;
    switch (piece.kind) {
    case MapObjectKind::Terrace:
        buildTerrace(w, piece, seed);
        break;
    case MapObjectKind::Ramp:
        buildRamp(w, piece, seed);
        break;
    case MapObjectKind::Stairs:
        buildStairs(w, piece, seed);
        break;
    case MapObjectKind::Basin:
        buildBasin(w, piece, terrain, seed);
        break;
    default:
        break;
    }
}

ArenaGround buildArenaGround(nu::MeshFactory& factory, TerrainMeshes& meshesOut, const IslandShape& island,
                             const Terrain& terrain, nu::Vec2 spawnXZ) {
    ArenaGround result;
    const float s = kArenaScaleV2;
    const IslandShape islandV1 = island.scaled(1.0f / s);

    // ---- Ground grid: the island's footprint, its edge vertices pulled onto the outline ------
    nu::Vec2 lo;
    nu::Vec2 hi;
    island.bounds(lo, hi);
    lo -= nu::Vec2{kGroundCellSize};
    hi += nu::Vec2{kGroundCellSize};
    const int nx = static_cast<int>(std::ceil((hi.x - lo.x) / kGroundCellSize));
    const int nz = static_cast<int>(std::ceil((hi.y - lo.y) / kGroundCellSize));
    MeshBuilder ground;
    std::vector<uint8_t> inside(static_cast<size_t>((nx + 1) * (nz + 1)), 0);
    ground.verts.reserve(inside.size());
    const auto groundAt = [&](nu::Vec2 p) { return terrain.groundHeight(p); };
    for (int j = 0; j <= nz; ++j) {
        for (int i = 0; i <= nx; ++i) {
            const nu::Vec2 p = lo + nu::Vec2{static_cast<float>(i), static_cast<float>(j)} * kGroundCellSize;
            const bool in = island.walkable(p, 0.0f, false);
            inside[static_cast<size_t>(j * (nx + 1) + i)] = in ? 1 : 0;
            nu::Vec2 q = p;
            if (!in) {
                const nu::Vec3 c = island.clampInside({p.x, 0.0f, p.y}, 0.0f);
                q = {c.x, c.z};
            }
            const float h = groundAt(q);
            constexpr float e = kGroundCellSize * 0.5f;
            const nu::Vec3 n = glm::normalize(nu::Vec3{groundAt(q - nu::Vec2{e, 0.0f}) - groundAt(q + nu::Vec2{e, 0.0f}),
                                                       2.0f * e,
                                                       groundAt(q - nu::Vec2{0.0f, e}) - groundAt(q + nu::Vec2{0.0f, e})});
            const nu::Vec2 rel = (q - island.center) / (nu::Vec2{kIslandRadiusX, kIslandRadiusZ} * s);
            const float edge = glm::length(rel);
            nu::Vec3 color = groundColor(q.x / s, q.y / s, islandV1) * (1.0f - 0.3f * smooth(0.85f, 1.0f, edge));
            color = lerp3(color, nu::Vec3{0.035f, 0.04f, 0.045f}, smooth(-0.05f, -1.0f, h)); // basin floors: ink-soaked
            nu::Vertex v{};
            v.position = {q.x, h, q.y};
            v.normal = n;
            v.uv = q * (0.25f / s);
            v.color = {color, 1.0f};
            ground.verts.push_back(v);
        }
    }
    const auto vi = [&](int i, int j) { return static_cast<uint32_t>(j * (nx + 1) + i); };
    for (int j = 0; j < nz; ++j) {
        for (int i = 0; i < nx; ++i) {
            if (!(inside[vi(i, j)] || inside[vi(i + 1, j)] || inside[vi(i, j + 1)] || inside[vi(i + 1, j + 1)])) {
                continue;
            }
            // Wound counter-clockwise seen from above (+Y).
            ground.indices.insert(ground.indices.end(),
                                  {vi(i, j), vi(i, j + 1), vi(i + 1, j + 1), vi(i, j), vi(i + 1, j + 1), vi(i + 1, j)});
        }
    }
    result.collisionVertices.reserve(ground.verts.size());
    for (const nu::Vertex& v : ground.verts) {
        result.collisionVertices.push_back(v.position);
    }
    result.collisionIndices = ground.indices;

    // ---- Dressing on the ground (v1 units, scaled at the end) --------------------------------
    GroundQuery query;
    query.height = [&](nu::Vec2 p) { return terrain.groundHeight(p * s) / s; };
    query.keepClear = [&](nu::Vec2 p, float margin) {
        return terrain.underPiece(p * s, margin * s) || terrain.nearBasinRim(p * s, margin * s);
    };
    const nu::Vec2 landing = spawnXZ / s;
    const bool withLanding = !query.keepClear(landing, 1.6f) && std::abs(query.height(landing)) < 0.01f;

    MeshBuilder paving;
    buildPaving(paving, islandV1, landing, withLanding, query);
    if (withLanding && islandV1.walkable(landing, 0.0f, false)) {
        result.landingTop = kSpawnLandingTop * s;
        result.colliders.push_back({{spawnXZ.x, result.landingTop * 0.5f, spawnXZ.y},
                                    {kSpawnLandingHalf.x * s, result.landingTop * 0.5f, kSpawnLandingHalf.y * s},
                                    nu::Quat{1.0f, 0.0f, 0.0f, 0.0f}});
    }
    // Scattered pebbles.
    for (int k = 0; k < 120; ++k) {
        const nu::Vec2 p{range(k, 51, -kIslandRadiusX * 0.86f, kIslandRadiusX * 0.86f),
                         range(k, 52, islandV1.wallZ + 2.0f, islandV1.center.y + kIslandRadiusZ * 0.92f)};
        const bool spawnLane = std::abs(p.x - landing.x) < 4.0f && std::abs(p.y - landing.y) < 6.0f; // the opening shot
        if (spawnLane || !islandV1.walkable(p, 1.0f, false) || query.keepClear(p, 0.3f)) {
            continue;
        }
        const float sz = range(k, 53, 0.08f, 0.28f);
        const float tone = range(k, 54, 0.09f, 0.2f);
        paving.box(glm::translate(nu::Mat4{1.0f}, nu::Vec3{p.x, query.height(p) + sz * 0.35f, p.y}) *
                       glm::rotate(nu::Mat4{1.0f}, range(k, 55, 0.0f, kPi), nu::Vec3{0.0f, 1.0f, 0.0f}) *
                       glm::scale(nu::Mat4{1.0f}, nu::Vec3{sz, sz * 0.7f, sz * 1.2f}),
                   nu::Vec3{tone, tone * 0.95f, tone * 0.92f});
    }
    MeshBuilder puddles;
    buildPuddles(puddles, islandV1, query);
    // Ink veins seeping in from the shore.
    MeshBuilder veins;
    const int outlineCount = static_cast<int>(islandV1.outline.size());
    for (int v = 0; v < 10; ++v) {
        const int start = (outlineCount / 8) + static_cast<int>(hash01(v, 41) * static_cast<float>(outlineCount / 3));
        nu::Vec2 p = islandV1.outline[static_cast<size_t>(start % outlineCount)];
        nu::Vec2 dir = glm::normalize(islandV1.center - p);
        float ang = std::atan2(dir.y, dir.x);
        for (int k = 0; k < 7; ++k) {
            ang += (hash01(v * 16 + k, 42) - 0.5f) * 1.1f;
            const float len = range(v * 16 + k, 43, 1.1f, 2.2f);
            const nu::Vec2 q = p + nu::Vec2{std::cos(ang), std::sin(ang)} * len;
            const nu::Vec2 m = (p + q) * 0.5f;
            const float width = range(v * 16 + k, 44, 0.08f, 0.16f) * (1.0f - static_cast<float>(k) * 0.09f);
            if (!query.keepClear(m, len * 0.5f)) {
                veins.box(glm::translate(nu::Mat4{1.0f}, nu::Vec3{m.x, query.height(m) + 0.012f, m.y}) *
                              glm::rotate(nu::Mat4{1.0f}, std::atan2(-(q.y - p.y), q.x - p.x), nu::Vec3{0.0f, 1.0f, 0.0f}) *
                              glm::scale(nu::Mat4{1.0f}, nu::Vec3{len + width, 0.02f, width}),
                          nu::Vec3{0.012f, 0.013f, 0.016f});
            }
            p = q;
        }
    }
    for (MeshBuilder* mb : {&paving, &puddles, &veins}) {
        for (nu::Vertex& v : mb->verts) {
            v.position *= s;
        }
    }

    // ---- Terrain pieces -----------------------------------------------------------------------
    MeshBuilder pieces;
    for (const TerrainPiece& piece : terrain.pieces()) {
        buildTerrainPiece(pieces, piece, terrain);
    }
    terrain.appendColliders(result.colliders);

    // ---- GPU meshes and draws -----------------------------------------------------------------
    const auto upload = [&](MeshBuilder& mb, nu::GpuMesh& mesh, float roughness, float metallic, bool shadow) -> nu::DrawItem* {
        if (mb.empty()) {
            return nullptr;
        }
        mesh = factory.create(mb.verts, mb.indices);
        nu::DrawItem d;
        d.mesh = &mesh;
        d.material.baseColor = {1.0f, 1.0f, 1.0f, 1.0f};
        d.material.roughness = roughness;
        d.material.metallic = metallic;
        d.castShadow = shadow;
        result.draws.push_back(d);
        return &result.draws.back();
    };
    upload(ground, meshesOut.ground, 0.95f, 0.0f, false);
    upload(paving, meshesOut.paving, 0.55f, 0.0f, false); // damp stone
    if (nu::DrawItem* d = upload(puddles, meshesOut.puddles, 0.05f, 0.7f, false)) {
        d->material.mapFlags = nu::kMapWater;
    }
    if (nu::DrawItem* d = upload(veins, meshesOut.veins, 0.12f, 0.0f, false)) {
        d->material.emissive = {0.0f, 0.0f, 0.0f, 1.0f}; // a wet seep: dark, glossy, unlit
    }
    upload(pieces, meshesOut.pieces, 0.85f, 0.0f, true);
    NU_LOG_INFO("Arena ground: {} terrain pieces, {} ground tris, {} piece verts", terrain.pieces().size(),
                ground.indices.size() / 3, pieces.verts.size());
    return result;
}

} // namespace nine
