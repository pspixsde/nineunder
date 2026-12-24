// Arena I ground and terrain pieces (PLAYTEST #2): the island ground as a grid that dips into
// basins, the paving / litter / veins lying on it, and the terraces, ramps, stairs
// and basin walls. Ground dressing is authored in v1 units like arena_dressing.cpp and scaled
// by kArenaScaleV2; the ground grid and the pieces are built in world units (the map's units).
#include "arena_terrain.hpp"

#include "arena_dressing.hpp"
#include "procgen.hpp"
#include "props.hpp"

#include "nu/core/log.hpp"

#include <algorithm>
#include <cmath>
#include <future>
#include <string>

namespace nine {
namespace {

using procgen::hash01;
using procgen::range;

constexpr float kPi = 3.14159265f;

[[nodiscard]] float smooth(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/// Tint of the mud (v1 units): scorched patches, pale dust, ink-stained toward the shore.
[[nodiscard]] nu::Vec3 groundTint(float x, float z, const IslandShape& islandV1) {
    const float n = 0.5f + 0.25f * std::sin(x * 0.31f + z * 0.17f) + 0.2f * std::sin(x * 0.11f - z * 0.29f + 1.3f);
    const float tone = 0.72f + 0.55f * smooth(0.2f, 0.95f, n);
    const float shore = islandV1.shore({x, z});
    return nu::Vec3{tone, tone * 0.99f, tone * 0.97f} * (1.0f - 0.35f * shore);
}

[[nodiscard]] nu::Vec3 stoneTone(int seed, int salt, float lo, float hi) {
    const float t = range(seed, salt, lo, hi);
    const float warm = range(seed, salt + 700, -0.03f, 0.03f);
    return {t * (1.0f + warm), t, t * (1.0f - warm)};
}

/// Blocks in a piece's local frame (x across, z along, y absolute height), yawed into the world.
struct PieceWriter {
    SceneBuilder& out;
    const TerrainPiece& piece;

    void block(EnvMat mat, const nu::Vec3& localCenter, const nu::Vec3& size, const nu::Vec3& color, int seed,
               float extraYaw = 0.0f, float pitch = 0.0f, float bevel = 0.04f, float wet = 0.0f, bool bottom = false) {
        const nu::Vec2 c = piece.toWorld({localCenter.x, localCenter.z});
        nu::Mat4 m = glm::translate(nu::Mat4{1.0f}, nu::Vec3{c.x, localCenter.y, c.y}) *
                     glm::rotate(nu::Mat4{1.0f}, piece.yaw + extraYaw, nu::Vec3{0.0f, 1.0f, 0.0f});
        if (pitch != 0.0f) {
            m = m * glm::rotate(nu::Mat4{1.0f}, pitch, nu::Vec3{1.0f, 0.0f, 0.0f});
        }
        BlockStyle style;
        style.seed = seed;
        style.bevel = bevel;
        style.wet = wet;
        style.bottom = bottom;
        out[mat].block(m, size, color, style);
    }

    [[nodiscard]] nu::Vec3 world(float x, float y, float z) const {
        const nu::Vec2 c = piece.toWorld({x, z});
        return {c.x, y, c.y};
    }
};

/// A run of coursed masonry from local `a` to `b` (x, z): blocks standing `depth` deep behind
/// that line, between heights `y0` and `y1`.
void masonry(PieceWriter& w, nu::Vec2 a, nu::Vec2 b, nu::Vec2 inward, float depth, float y0, float y1, int seed,
             float dark = 1.0f, float wet = 0.0f) {
    const nu::Vec2 d = b - a;
    const float len = glm::length(d);
    if (len < 0.1f || y1 - y0 < 0.08f) {
        return;
    }
    const nu::Vec2 dir = d / len;
    const float yaw = std::atan2(-dir.y, dir.x); // block length along the wall
    const int courses = std::max(1, static_cast<int>(std::round((y1 - y0) / 0.44f)));
    const float height = (y1 - y0) / static_cast<float>(courses);
    for (int c = 0; c < courses; ++c) {
        float at = 0.0f;
        int k = 0;
        while (at < len - 0.02f) {
            const int id = seed + c * 53 + k++;
            float blockLen = range(id, 71, 0.62f, 1.25f) * (k == 1 && c % 2 == 1 ? 0.55f : 1.0f); // broken joints
            if (len - at - blockLen < 0.3f) {
                blockLen = len - at;
            }
            const float proud = range(id, 72, -0.018f, 0.03f);
            const nu::Vec2 mid = a + dir * (at + blockLen * 0.5f) + inward * (depth * 0.5f - proud);
            const float low = c == 0 ? 0.84f : 1.0f; // splashed with mud
            w.block(EnvMat::Limestone, {mid.x, y0 + (static_cast<float>(c) + 0.5f) * height, mid.y},
                    {blockLen - 0.018f, height - 0.014f, depth}, stoneTone(id, 73, 0.62f, 0.92f) * (dark * low), id,
                    yaw + range(id, 74, -0.006f, 0.006f), 0.0f, 0.032f, wet);
            at += blockLen;
        }
    }
}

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
        float blockLen = range(id, 1, 1.0f, 1.6f);
        if (len - at - blockLen < 0.4f) {
            blockLen = len - at;
        }
        if (!(broken && hash01(id, 2) < 0.22f)) {
            const nu::Vec2 mid = a + dir * (at + blockLen * 0.5f) + inward * 0.21f; // 0.1 proud of the wall
            const float h = range(id, 3, 0.26f, 0.32f);
            const float drop = broken ? range(id, 4, 0.0f, 0.05f) : 0.0f;
            w.block(EnvMat::Limestone, {mid.x, top + 0.03f - h * 0.5f - drop, mid.y}, {blockLen - 0.025f, h, 0.62f},
                    stoneTone(id, 5, 0.85f, 1.1f), id, yaw + range(id, 6, -0.015f, 0.015f), 0.0f, 0.045f, 0.0f, true);
        }
        at += blockLen;
    }
}

/// Rows of slabs over a local rectangle, tops at `top`.
void slabs(PieceWriter& w, nu::Vec2 lo, nu::Vec2 hi, float top, bool broken, int seed) {
    int row = 0;
    for (float z = lo.y; z < hi.y - 0.05f; ++row) {
        float depth = range(seed + row, 20, 0.75f, 1.2f);
        if (hi.y - z - depth < 0.35f) {
            depth = hi.y - z;
        }
        float x = lo.x;
        int col = 0;
        while (x < hi.x - 0.05f) {
            const int id = seed + row * 37 + col++;
            float width = range(id, 21, 0.75f, 1.45f);
            if (hi.x - x - width < 0.35f) {
                width = hi.x - x;
            }
            const bool sunk = broken && hash01(id, 23) < 0.15f;
            w.block(EnvMat::Slate, {x + width * 0.5f, top - 0.09f + range(id, 24, 0.0f, 0.014f) - (sunk ? 0.03f : 0.0f), z + depth * 0.5f},
                    {width - 0.025f, 0.2f, depth - 0.025f}, stoneTone(id, 22, 0.82f, 1.12f) * (sunk ? 0.75f : 1.0f), id,
                    range(id, 25, -0.006f, 0.006f), range(id, 26, -0.004f, 0.004f), 0.026f, sunk ? 0.3f : 0.05f);
            x += width;
        }
        z += depth;
    }
}

void buildTerrace(PieceWriter& w, const TerrainPiece& p, int seed) {
    const float top = p.base + p.size.y;
    const float bottom = p.base - 0.3f;
    const float hw = p.size.x * 0.5f;
    const float hd = p.size.z * 0.5f;
    const bool broken = p.variant == 1;
    constexpr float kDepth = 0.5f;

    // Retaining walls: coursed blocks on a heavier plinth, a dark core showing through the joints.
    const nu::Vec3 core{0.3f, 0.3f, 0.29f};
    {
        const nu::Vec3 c = w.world(0.0f, (bottom + top - 0.2f) * 0.5f, 0.0f);
        w.out[EnvMat::Mud].box(glm::translate(nu::Mat4{1.0f}, c) * glm::rotate(nu::Mat4{1.0f}, p.yaw, nu::Vec3{0.0f, 1.0f, 0.0f}) *
                                   glm::scale(nu::Mat4{1.0f}, nu::Vec3{p.size.x - 0.12f, top - 0.2f - bottom, p.size.z - 0.12f}),
                               core);
    }
    struct Run {
        nu::Vec2 a;
        nu::Vec2 b;
        nu::Vec2 inward;
    };
    const Run runs[4] = {{{-hw, -hd}, {hw, -hd}, {0.0f, 1.0f}},
                         {{-hw, hd}, {hw, hd}, {0.0f, -1.0f}},
                         {{-hw, -hd + kDepth}, {-hw, hd - kDepth}, {1.0f, 0.0f}},
                         {{hw, -hd + kDepth}, {hw, hd - kDepth}, {-1.0f, 0.0f}}};
    int side = 0;
    for (const Run& r : runs) {
        const int id = seed + 1000 * ++side;
        masonry(w, r.a, r.b, r.inward, kDepth, p.base + 0.36f, top - 0.22f, id);
        masonry(w, r.a - r.inward * 0.1f, r.b - r.inward * 0.1f, r.inward, kDepth, bottom, p.base + 0.38f, id + 500, 0.85f, 0.15f);
    }

    slabs(w, {-hw + 0.5f, -hd + 0.5f}, {hw - 0.5f, hd - 0.5f}, top, broken, seed);

    // Coping along the four edges (corners belong to the x-runs).
    copingRow(w, {-hw - 0.1f, -hd}, {hw + 0.1f, -hd}, {0.0f, 1.0f}, top, broken, seed + 100);
    copingRow(w, {-hw - 0.1f, hd}, {hw + 0.1f, hd}, {0.0f, -1.0f}, top, broken, seed + 200);
    copingRow(w, {-hw, -hd + 0.52f}, {-hw, hd - 0.52f}, {1.0f, 0.0f}, top, broken, seed + 300);
    copingRow(w, {hw, -hd + 0.52f}, {hw, hd - 0.52f}, {-1.0f, 0.0f}, top, broken, seed + 400);
    int corner = 0;
    for (const nu::Vec2& c : {nu::Vec2{-1.0f, -1.0f}, nu::Vec2{1.0f, -1.0f}, nu::Vec2{-1.0f, 1.0f}, nu::Vec2{1.0f, 1.0f}}) {
        // Corner piers: quoins a little proud of the walls, the way the reference's terrace ends are.
        const int courses = std::max(2, static_cast<int>(std::round((top - bottom) / 0.6f)));
        const float h = (top + 0.07f - bottom) / static_cast<float>(courses);
        ++corner;
        for (int k = 0; k < courses; ++k) {
            const int id = seed + 600 + corner * 20 + k;
            const float wide = k % 2 == 0 ? 0.80f : 0.70f;
            w.block(EnvMat::Limestone, {c.x * (hw - 0.25f), bottom + (static_cast<float>(k) + 0.5f) * h, c.y * (hd - 0.25f)},
                    {wide, h - 0.014f, 1.5f - wide}, stoneTone(id, 13, 0.78f, 1.0f), id, range(id, 14, -0.01f, 0.01f), 0.0f, 0.05f);
        }
    }
}

void buildRamp(PieceWriter& w, const TerrainPiece& p, int seed) {
    const float hw = p.size.x * 0.5f;
    const float hl = p.size.z * 0.5f;
    const float low = p.lowTop();
    const float high = p.highTop();
    const float floor = p.base - 0.3f;
    // Rubble sides under a paved deck.
    constexpr float kDrop = 0.16f;
    const nu::Vec3 side{0.95f, 0.95f, 0.93f};
    const float hs = hw - 0.06f;
    const nu::Vec3 fl = w.world(-hs, low - kDrop, -hl);
    const nu::Vec3 fr = w.world(hs, low - kDrop, -hl);
    const nu::Vec3 bl = w.world(-hs, high - kDrop, hl);
    const nu::Vec3 br = w.world(hs, high - kDrop, hl);
    const nu::Vec3 flB = w.world(-hs, floor, -hl);
    const nu::Vec3 frB = w.world(hs, floor, -hl);
    const nu::Vec3 blB = w.world(-hs, floor, hl);
    const nu::Vec3 brB = w.world(hs, floor, hl);
    MeshBuilder& rubble = w.out[EnvMat::Rubble];
    rubble.quad(flB, blB, bl, fl, side); // -x side
    rubble.quad(frB, fr, br, brB, side); // +x side
    rubble.quad(blB, brB, br, bl, side); // back
    rubble.quad(flB, fl, fr, frB, side); // front lip
    w.out[EnvMat::Mud].quad(fl, bl, br, fr, nu::Vec3{0.5f}); // under the joints

    const float slope = std::atan2(p.size.y, p.size.z);
    const float length = std::sqrt(p.size.z * p.size.z + p.size.y * p.size.y);
    const nu::Vec2 along{std::cos(slope), std::sin(slope)}; // (z, y) up the slope
    constexpr float kKerb = 0.34f;
    const auto lay = [&](EnvMat mat, float x, float t, float width, float depth, float thick, float rise, const nu::Vec3& tone, int id, float bevel) {
        // Centre of a block whose top lies `rise` over the slope's surface.
        const float sink = rise - thick * 0.5f;
        w.block(mat, {x, low + along.y * t + along.x * sink, -hl + along.x * t - along.y * sink}, {width, thick, depth}, tone, id, 0.0f, -slope, bevel, 0.1f);
    };
    int row = 0;
    for (float t = 0.0f; t < length - 0.05f; ++row) { // setts across the slope, every third row a raised grip
        float depth = range(seed + row, 42, 0.42f, 0.62f);
        if (length - t - depth < 0.3f) {
            depth = length - t;
        }
        const bool grip = row % 3 == 2;
        float x = -hw + kKerb;
        int col = 0;
        while (x < hw - kKerb - 0.05f) {
            const int id = seed + 100 + row * 23 + col++;
            float width = range(id, 44, 0.5f, 0.95f);
            if (hw - kKerb - x - width < 0.3f) {
                width = hw - kKerb - x;
            }
            lay(EnvMat::Slate, x + width * 0.5f, t + depth * 0.5f, width - 0.02f, depth - 0.02f, 0.24f,
                (grip ? 0.022f : 0.004f) + range(id, 45, 0.0f, 0.01f), stoneTone(id, 46, 0.8f, 1.1f) * (grip ? 0.88f : 1.0f), id, 0.026f);
            x += width;
        }
        t += depth;
    }
    for (const float sx : {-1.0f, 1.0f}) {
        int k = 0;
        for (float t = 0.0f; t < length - 0.05f; ++k) {
            const int id = seed + 900 + k + (sx > 0.0f ? 60 : 0);
            float len = range(id, 47, 0.8f, 1.35f);
            if (length - t - len < 0.4f) {
                len = length - t;
            }
            lay(EnvMat::Limestone, sx * (hw - kKerb * 0.5f + 0.02f), t + len * 0.5f, kKerb, len - 0.02f, 0.34f, 0.06f, stoneTone(id, 48, 0.85f, 1.08f), id, 0.04f);
            t += len;
        }
    }
}

void buildStairs(PieceWriter& w, const TerrainPiece& p, int seed) {
    const float hw = p.size.x * 0.5f;
    const float hl = p.size.z * 0.5f;
    const int steps = p.stepCount();
    const float riser = p.riser();
    const float tread = p.size.z / static_cast<float>(steps);
    const bool broken = p.variant == 1;
    {   // The body under the treads: rubble cheeks, stepping up with them.
        const nu::Vec3 tone{0.95f, 0.95f, 0.93f};
        for (int k = 1; k < steps; ++k) {
            const float z0 = -hl + static_cast<float>(k) * tread + 0.06f;
            const float y1 = p.base + static_cast<float>(k + 1) * riser - 0.1f;
            const nu::Vec3 c = w.world(0.0f, (p.base - 0.3f + y1) * 0.5f, (z0 + hl) * 0.5f);
            w.out[EnvMat::Rubble].box(glm::translate(nu::Mat4{1.0f}, c) * glm::rotate(nu::Mat4{1.0f}, p.yaw, nu::Vec3{0.0f, 1.0f, 0.0f}) *
                                          glm::scale(nu::Mat4{1.0f}, nu::Vec3{p.size.x - 0.08f, y1 - (p.base - 0.3f), hl - z0}),
                                      tone);
        }
    }
    for (int k = 0; k < steps; ++k) {
        const float front = -hl + static_cast<float>(k) * tread;
        const float top = p.base + static_cast<float>(k + 1) * riser;
        // Each step is a few blocks across, running under the next one; broken flights have worn,
        // sunk and chipped edges.
        float x = -hw;
        int b = 0;
        while (x < hw - 0.05f) {
            const int id = seed + k * 17 + b++;
            float width = range(id, 50, 0.8f, 1.5f);
            if (hw - x - width < 0.4f) {
                width = hw - x;
            }
            float blockTop = top;
            float nose = 0.0f;
            if (broken && hash01(id, 51) < 0.35f) {
                blockTop -= range(id, 52, 0.02f, 0.07f);
                nose = range(id, 53, 0.03f, 0.12f); // chipped front edge
            }
            const float depth = std::min(tread + 0.22f, hl - front) - nose;
            const float height = riser + (k == 0 ? 0.25f : 0.05f);
            w.block(EnvMat::Limestone, {x + width * 0.5f, blockTop - height * 0.5f, front + nose + depth * 0.5f},
                    {width - 0.018f, height, depth}, stoneTone(id, 54, 0.78f, 1.05f), id,
                    broken ? range(id, 55, -0.02f, 0.02f) : 0.0f, broken ? range(id, 56, -0.012f, 0.02f) : 0.0f,
                    broken ? 0.05f : 0.036f, 0.06f);
            x += width;
        }
    }
}

void buildBasin(PieceWriter& w, const TerrainPiece& p, const Terrain& terrain, int seed) {
    const float hw = p.size.x * 0.5f;
    const float hd = p.size.z * 0.5f;
    const float floorY = p.base - p.size.y;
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
            const nu::Vec2 from = s.a + dir * (static_cast<float>(i) * segLen);
            const nu::Vec2 mid = from + dir * (segLen * 0.5f) + s.inward * (kThick * 0.5f);
            if (opening(mid + s.inward * 0.3f)) {
                continue;
            }
            const int id = seed + k;
            // The wall's face is on the basin side, so the blocks stand behind that line.
            const nu::Vec2 face = s.inward * kThick;
            masonry(w, from + face, from + face + dir * segLen, -s.inward, kThick, floorY - 0.12f, p.base - 0.07f, id * 131, 0.82f, 0.22f);
            if (p.variant == 1 && hash01(id, 60) < 0.2f) {
                continue; // the coping stone has gone
            }
            // Coping flush with the ground, a little proud of the rim on the basin side.
            w.block(EnvMat::Limestone, {mid.x + s.inward.x * 0.06f, p.base - 0.07f, mid.y + s.inward.y * 0.06f}, {segLen - 0.022f, 0.24f, kThick + 0.16f},
                    stoneTone(id, 62, 0.85f, 1.1f), id, yaw + range(id, 63, -0.012f, 0.012f), 0.0f, 0.045f, 0.05f, true);
        }
    }
}

/// Terrace / ramp / stairs / basin geometry for one piece, in world units.
void buildTerrainPiece(SceneBuilder& out, const EnvArt& art, const TerrainPiece& piece, const Terrain& terrain) {
    PieceWriter w{out, piece};
    const int seed = static_cast<int>(std::floor(piece.center.x * 7.0f)) * 92821 +
                     static_cast<int>(std::floor(piece.center.y * 7.0f)) * 68917;
    switch (piece.kind) {
    case MapObjectKind::Terrace:
        buildTerrace(w, piece, seed);
        // Rubble where a broken terrace's coping came down (low heaps: nothing to walk into).
        for (int k = 0; piece.variant == 1 && k < 9; ++k) {
            const int id = seed + 500 + k;
            const int side = k % 4;
            const float hx = piece.size.x * 0.5f + range(id, 32, 0.25f, 0.7f);
            const float hz = piece.size.z * 0.5f + range(id, 32, 0.25f, 0.7f);
            const float along = range(id, 30, -0.9f, 0.9f);
            const nu::Vec2 at = piece.toWorld(side == 0 ? nu::Vec2{along * hx, -hz} : side == 1 ? nu::Vec2{along * hx, hz}
                                                                    : side == 2 ? nu::Vec2{-hx, along * hz} : nu::Vec2{hx, along * hz});
            if (terrain.underPiece(at, 0.4f) || terrain.nearBasinRim(at, 0.4f)) {
                continue;
            }
            const float s = range(id, 33, 0.35f, 0.6f);
            art.merge("rubble_" + std::to_string(k % 3),
                      glm::translate(nu::Mat4{1.0f}, nu::Vec3{at.x, piece.base - 0.02f, at.y}) *
                          glm::rotate(nu::Mat4{1.0f}, range(id, 35, 0.0f, 2.0f * kPi), nu::Vec3{0.0f, 1.0f, 0.0f}) *
                          glm::scale(nu::Mat4{1.0f}, nu::Vec3{s}),
                      out, nu::Vec3{range(id, 34, 0.8f, 1.0f)});
        }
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

} // namespace

ArenaGround buildArenaGround(nu::MeshFactory& factory, MeshPool& pool, const EnvArt& art, const IslandShape& island,
                             const Terrain& terrain, nu::Vec2 spawnXZ, std::span<const MapObject> props) {
    ArenaGround result;
    const float s = kArenaScaleV2;
    const IslandShape islandV1 = island.scaled(1.0f / s);

    // ---- Ground grid: the island's footprint, its edge vertices pulled onto the outline ------
    nu::Vec2 lo;
    nu::Vec2 hi;
    island.bounds(lo, hi);
    lo = glm::floor(lo) - nu::Vec2{kGroundCellSize}; // whole metres, so that basin rims fall on grid lines
    hi += nu::Vec2{kGroundCellSize};
    const int nx = static_cast<int>(std::ceil((hi.x - lo.x) / kGroundCellSize));
    const int nz = static_cast<int>(std::ceil((hi.y - lo.y) / kGroundCellSize));
    MeshBuilder ground;
    std::vector<uint8_t> inside(static_cast<size_t>((nx + 1) * (nz + 1)), 0);
    std::vector<uint32_t> index(inside.size(), UINT32_MAX);
    const auto groundAt = [&](nu::Vec2 p) { return terrain.groundHeight(p); };
    const auto node = [&](int i, int j) { return static_cast<size_t>(j * (nx + 1) + i); };
    const auto place = [&](int i, int j) { return lo + nu::Vec2{static_cast<float>(i), static_cast<float>(j)} * kGroundCellSize; };
    for (int j = 0; j <= nz; ++j) {
        for (int i = 0; i <= nx; ++i) {
            inside[node(i, j)] = island.landDistance(place(i, j)) > 0.0f ? 1 : 0;
        }
    }
    const auto used = [&](int i, int j) { // a corner of a cell that reaches into the ground
        for (int dj = -1; dj <= 1; ++dj) {
            for (int di = -1; di <= 1; ++di) {
                if (i + di >= 0 && j + dj >= 0 && i + di <= nx && j + dj <= nz && inside[node(i + di, j + dj)] != 0) {
                    return true;
                }
            }
        }
        return false;
    };
    for (int j = 0; j <= nz; ++j) {
        for (int i = 0; i <= nx; ++i) {
            if (!used(i, j)) {
                continue;
            }
            nu::Vec2 q = place(i, j);
            if (inside[node(i, j)] == 0) { // onto the edge, and a little over: a cell cuts its corners
                for (int k = 0; k < 3; ++k) {
                    q += island.outward(q) * (island.landDistance(q) + 0.1f);
                }
            }
            const float h = groundAt(q);
            constexpr float e = kGroundCellSize * 0.5f;
            const nu::Vec3 n = glm::normalize(nu::Vec3{groundAt(q - nu::Vec2{e, 0.0f}) - groundAt(q + nu::Vec2{e, 0.0f}),
                                                       2.0f * e,
                                                       groundAt(q - nu::Vec2{0.0f, e}) - groundAt(q + nu::Vec2{0.0f, e})});
            const float edge = smooth(6.0f, 0.0f, island.landDistance(q));
            const float sunken = smooth(-0.05f, -1.0f, h - island.height(q)); // basin floors: ink-soaked
            const nu::Vec3 color = groundTint(q.x / s, q.y / s, islandV1) * (1.0f - 0.3f * edge) * (1.0f - 0.4f * sunken);
            nu::Vertex v{};
            v.position = {q.x, h, q.y};
            v.normal = n;
            v.uv = q / envTileSize(EnvMat::Mud);
            v.color = {color, 1.0f - std::clamp(groundWetness(q / s, islandV1) + 0.35f * sunken, 0.0f, 0.95f)};
            v.tangent = {1.0f, 0.0f, 0.0f, 1.0f};
            index[node(i, j)] = static_cast<uint32_t>(ground.verts.size());
            ground.verts.push_back(v);
        }
    }
    const auto vi = [&](int i, int j) { return index[node(i, j)]; };
    for (int j = 0; j < nz; ++j) {
        for (int i = 0; i < nx; ++i) {
            if (!(inside[node(i, j)] || inside[node(i + 1, j)] || inside[node(i, j + 1)] || inside[node(i + 1, j + 1)])) {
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

    // The pieces only read the terrain, so they build beside the dressing (the editor rebuilds live).
    std::future<SceneBuilder> piecesJob = std::async(std::launch::async, [&] {
        SceneBuilder out;
        for (const TerrainPiece& piece : terrain.pieces()) {
            buildTerrainPiece(out, art, piece, terrain);
        }
        return out;
    });

    SceneBuilder dressing(s);
    std::vector<nu::Vec3> footprints; // x, z, radius: grass grows beside a column, never through it
    for (const MapObject& prop : props) {
        if (prop.kind == MapObjectKind::InkPool) {
            footprints.push_back({prop.position.x, prop.position.z, prop.radius + 0.45f});
        }
        std::vector<PropCollider> colliders;
        if (isPropKind(prop.kind)) {
            appendPropColliders(prop, colliders);
        }
        for (const PropCollider& c : colliders) {
            if (c.center.y - c.halfExtents.y < prop.position.y + 0.5f) { // not the beam overhead
                footprints.push_back({c.center.x, c.center.z, glm::length(nu::Vec2{c.halfExtents.x, c.halfExtents.z}) * (c.round ? 0.71f : 1.0f)});
            }
        }
    }
    query.occupied = [&](nu::Vec2 p, float margin) {
        return std::any_of(footprints.begin(), footprints.end(), [&](const nu::Vec3& f) {
            return glm::length(nu::Vec2{f.x, f.y} - p * s) < f.z + margin * s;
        });
    };
    const std::vector<SoilPatch> soil = soilPatches(islandV1, landing, query);
    buildPaving(dressing, islandV1, landing, withLanding, query, soil);
    buildLitter(dressing, art, islandV1, landing, query, soil);
    MeshBuilder veins;
    buildVeins(veins, islandV1, query);
    for (MeshBuilder& mb : dressing.parts) {
        for (nu::Vertex& v : mb.verts) {
            v.position *= s;
        }
    }
    for (nu::Vertex& v : veins.verts) {
        v.position *= s;
    }
    if (withLanding && islandV1.landDistance(landing) > 0.0f) {
        result.landingTop = kSpawnLandingTop * s;
        result.colliders.push_back({{spawnXZ.x, result.landingTop * 0.5f, spawnXZ.y},
                                    {kSpawnLandingHalf.x * s, result.landingTop * 0.5f, kSpawnLandingHalf.y * s},
                                    nu::Quat{1.0f, 0.0f, 0.0f, 0.0f}});
    }

    // ---- Terrain pieces -----------------------------------------------------------------------
    SceneBuilder pieces = piecesJob.get();
    terrain.appendColliders(result.colliders);

    // ---- GPU meshes and draws -----------------------------------------------------------------
    size_t pieceTriangles = 0;
    for (const MeshBuilder& mb : pieces.parts) {
        pieceTriangles += mb.indices.size() / 3;
    }
    const size_t groundTriangles = ground.indices.size() / 3;
    for (const MeshBuilder& tile : inTiles(ground, kTileMetres)) {
        nu::DrawItem land;
        land.mesh = pool.add(factory, tile);
        art.dress(land, EnvMat::Mud);
        land.castShadow = false;
        result.draws.push_back(land);
    }
    art.upload(factory, dressing, pool, result.draws, false);
    art.upload(factory, pieces, pool, result.draws);
    result.pieces = std::move(pieces);
    for (const EnvMat mat : {EnvMat::Limestone, EnvMat::Rock}) { // not the flat paving, not the grass
        result.litter[mat] = std::move(dressing[mat]);
    }
    if (!veins.empty()) {
        nu::DrawItem d; // a wet seep: a film of ink that mirrors the sky
        d.mesh = pool.add(factory, veins);
        d.material.baseColor = nu::Vec4{1.0f};
        d.material.mapFlags = nu::kMapSurface;
        d.castShadow = false;
        result.draws.push_back(d);
    }
    NU_LOG_INFO("Arena ground: {} terrain pieces ({} tris), {} ground tris", terrain.pieces().size(), pieceTriangles,
                groundTriangles);
    return result;
}

} // namespace nine
