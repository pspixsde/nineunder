// Arena I set dressing after the reference (references/archive/arena 1 reference image.jpeg): broken
// flagstones and puddles, a stony bank sinking into Inkin, mooring posts, and ground and ruins
// that run on into the mist so the level never reads as a floating island.
// Authored in v1 units like arena_greybox.cpp (scaled with the rest of the arena).
#include "arena_dressing.hpp"

#include "arena_greybox.hpp"
#include "level_ground.hpp"
#include "map_data.hpp"
#include "procgen.hpp"
#include "props.hpp"

#include <glm/gtc/matrix_inverse.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <future>
#include <limits>
#include <string>
#include <utility>

namespace nine {
namespace {

using procgen::hash01;
using procgen::range;

constexpr float kPi = 3.14159265f;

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

/// Uneven 0..1 noise that never repeats, about a unit to a bump: for broken stone, where wave() would show as ripples.
[[nodiscard]] float grit(float x, float z, int seed) {
    const auto at = [&](float i, float k) { return hash01(static_cast<int>(i) * 7919 + static_cast<int>(k) * 104729, seed); };
    const float i = std::floor(x);
    const float k = std::floor(z);
    const float u = smooth(0.0f, 1.0f, x - i);
    const float v = smooth(0.0f, 1.0f, z - k);
    return glm::mix(glm::mix(at(i, k), at(i + 1.0f, k), u), glm::mix(at(i, k + 1.0f), at(i + 1.0f, k + 1.0f), u), v);
}

/// How far the ground of a high way runs on past its edge before it breaks off: never the same for long, so that
/// no cliff is ruled along the path.
[[nodiscard]] float shoulder(const nu::Vec2& p, float floor) {
    return (0.35f + 1.15f * wave(p.x * 4.1f, p.y * 4.1f, 12.0f)) * smooth(0.6f, 1.6f, floor);
}

/// How far down a hole has broken off, 0..1, `t` metres in from its rim: a worn lip, two torn risers with a shelf below each, and
/// what fell off them in a slope into the ink. In places a slide has buried all of it.
[[nodiscard]] float brokenAway(float t, const nu::Vec2& p) {
    const float slow = wave(p.x * 2.6f, p.y * 2.6f, 21.0f);
    const float quick = 0.78f * grit(p.x * 0.34f, p.y * 0.34f, 361) + 0.22f * grit(p.x * 0.95f, p.y * 0.95f, 362);
    t = std::max(0.0f, t * (0.72f + 0.62f * slow) + 1.5f * (quick - 0.5f) * smooth(0.4f, 2.0f, t));
    const float shelf = 2.6f + 2.4f * wave(p.x * 3.7f, p.y * 3.7f, 23.0f); // never as broad for long
    float down = 0.03f * smooth(0.0f, 0.8f, t) + 0.21f * smooth(0.7f, 1.6f, t) + 0.05f * smooth(1.6f, shelf, t);
    down += 0.33f * smooth(shelf, shelf + 1.3f, t) + 0.06f * smooth(shelf + 1.3f, shelf + 2.9f, t) + 0.32f * smooth(shelf + 2.3f, shelf + 5.6f, t);
    const float slid = smooth(0.0f, 9.5f, t);
    return glm::mix(down, slid, 0.85f * smooth(0.66f, 0.82f, wave(p.x * 3.1f + 9.0f, p.y * 3.1f, 24.0f)));
}

constexpr float kSinkBed = 3.2f; ///< The bottom of a hole lies this far under its ink (m).

[[nodiscard]] float rawOutskirtsHeight(const nu::Vec2& p, const IslandShape& island, float d) {
    const float n = wave(p.x, p.y, 0.0f);
    const float floor = island.height(p);
    const float side = island.side(p) / island.unit;
    const float high = std::max(0.0f, side);
    // Low banks swell gently; crags stand up at once, ledge over ledge.
    const float foot = glm::mix(2.0f, 0.7f, smooth(1.6f, 4.0f, high));
    const float run = glm::mix(24.0f, 4.2f, smooth(1.6f, 4.0f, high));
    const float rough = high > 2.0f ? 0.62f + 0.62f * wave(p.x * 1.9f, p.y * 1.9f, 6.0f) : 0.35f + 0.65f * n;
    float up = high * smooth(foot, foot + run, d) * rough;
    up += high * 0.10f * std::sin(up * 4.2f + 3.0f * n) * smooth(2.0f, 4.0f, high);
    up = std::min(up, 3.2f + (up - 3.2f) * 0.55f); // no peaks: the high ones are worn down
    const float land = floor + 0.17f * smooth(0.0f, 1.2f, d) + up + 0.35f * (wave(p.x * 2.3f, p.y * 2.3f, 4.0f) - 0.5f) * smooth(0.5f, 3.0f, d) + 0.018f * d;
    // The higher the floor, the steeper its drop: a beach at the landing, cliffs over the channel.
    const float reach = glm::mix(11.0f, 3.4f, smooth(0.6f, 2.6f, floor));
    const float bottom = std::min(side, -1.2f) - 0.010f * d;
    const float past = std::max(0.0f, d - shoulder(p, floor));
    const float drop = floor + (bottom - floor) * (0.42f * smooth(0.0f, 0.24f * reach, past) + 0.58f * smooth(0.18f * reach, reach, past)) +
                       0.5f * (wave(p.x * 2.9f, p.y * 2.9f, 8.0f) - 0.5f) * smooth(0.4f, 1.6f, past);
    float h = glm::mix(land, drop, smooth(0.35f, -0.35f, side));
    if (const float in = island.sink(p) * island.unit; in > -3.0f) {
        const float over = floor * island.unit - (island.field->sinkInk - kSinkBed);
        const float t = std::min((d - shoulder(p, floor) - 0.35f) * island.unit, in);
        const float torn = 0.8f * (grit(p.x * 1.1f, p.y * 1.1f, 363) - 0.5f) + 0.25f * (grit(p.x * 2.9f, p.y * 2.9f, 364) - 0.5f);
        const float hole = floor - (over * brokenAway(t, p) - torn * smooth(0.6f, 2.0f, t)) / island.unit;
        h = glm::mix(h, hole, smooth(-3.0f, 0.0f, in));
    }
    const float north = smooth(0.0f, 4.0f, kIslandWallZ - p.y); // behind the wall: the cliff of the ink fall
    const float cliff = -0.3f - 9.0f * smooth(1.0f, 7.0f, d);   // under the path floor, not through it
    return glm::mix(h, cliff, north);
}

/// Height of the land at `p`, `d` beyond the ground's edge: beside high ground it climbs into crags,
/// beside low ground it falls away under Inkin (GroundShape::side).
[[nodiscard]] float outskirtsHeight(const nu::Vec2& p, const IslandShape& island, float d) {
    const float own = rawOutskirtsHeight(p, island, d);
    const float up = std::max(0.0f, island.side(p) / island.unit);
    const float blend = smooth(0.9f, 2.6f, d) * smooth(1.0f, 2.6f, up) * smooth(0.0f, -2.5f, island.sink(p));
    if (blend <= 0.0f) {
        return own;
    }
    // Weathered: where two slopes meet, the bare formula leaves cones and knife edges.
    float sum = own;
    float weight = 1.0f;
    for (int k = 0; k < 8; ++k) {
        const float a = 0.7853982f * static_cast<float>(k);
        const nu::Vec2 q = p + nu::Vec2{std::cos(a), std::sin(a)} * (k % 2 == 0 ? 1.7f : 0.9f);
        const float in = island.landDistance(q);
        if (in < 0.0f) {
            sum += rawOutskirtsHeight(q, island, -in);
            weight += 1.0f;
        }
    }
    float h = sum / weight;
    // Beds of stone, tilted a little: treads and risers instead of one long slope.
    const float bed = (h + 0.10f * p.x + 0.06f * p.y) / 0.85f + 1.1f * wave(p.x * 2.1f, p.y * 2.1f, 15.0f);
    const float in = bed - std::floor(bed);
    h += 0.42f * (smooth(0.25f, 0.8f, in) - in) * smooth(1.6f, 3.4f, up);
    return glm::mix(own, h, blend);
}

/// Grid lines from `lo` to `hi`, `step` apart, then ever wider for `reach` beyond both ends.
[[nodiscard]] std::vector<float> gridLines(float lo, float hi, float step, float reach) {
    std::vector<float> out;
    const int count = std::max(1, static_cast<int>(std::ceil((hi - lo) / step)));
    for (int i = 0; i <= count; ++i) {
        out.push_back(lo + (hi - lo) * static_cast<float>(i) / static_cast<float>(count));
    }
    float at = 0.0f;
    float wide = step;
    std::vector<float> before;
    while (at < reach) {
        wide *= 1.3f;
        at += wide;
        before.push_back(lo - at);
        out.push_back(hi + at);
    }
    out.insert(out.begin(), before.rbegin(), before.rend());
    return out;
}

/// Random points over the level, as many per area as `perOld` were over the court alone.
[[nodiscard]] int spread(const IslandShape& island, int perOld) {
    nu::Vec2 lo;
    nu::Vec2 hi;
    island.bounds(lo, hi);
    return static_cast<int>(static_cast<float>(perOld) * (hi.x - lo.x) * (hi.y - lo.y) / 4600.0f);
}

[[nodiscard]] nu::Vec2 spotIn(const IslandShape& island, int seed, int salt) {
    nu::Vec2 lo;
    nu::Vec2 hi;
    island.bounds(lo, hi);
    return {range(seed, salt, lo.x, hi.x), range(seed, salt + 1, std::max(lo.y, island.wallZ + 0.6f), hi.y)};
}

} // namespace

float outskirtsHeight(nu::Vec2 p, const IslandShape& island) {
    const float h = outskirtsHeight(p, island, std::max(0.0f, -island.landDistance(p)));
    const float room = island.headroom(p) - 0.9f * wave(p.x * 4.3f, p.y * 4.3f, 27.0f); // worn down under a chain, not cut off
    return std::min(h, room);
}

float inkLevel(nu::Vec2 p, const IslandShape& island) {
    if (island.field && island.field->dry) {
        return -1.0e4f;
    }
    return (island.sink(p) > -0.5f ? island.field->sinkInk : kInkWaterLevel * kArenaScaleV2) / island.unit;
}

/// A point of a hole's side. A height alone can only be fluted where it is steep, so the rock is pushed in and out along its beds:
/// harder ones stand out over softer ones, in blocks that change from bed to bed.
[[nodiscard]] nu::Vec3 tornSide(const nu::Vec2& p, const IslandShape& island) {
    const float h = outskirtsHeight(p, island);
    const float inside = smooth(0.0f, 1.2f, island.sink(p)) * smooth(-1.0f, -2.2f, island.landDistance(p)); // none where coarser land joins on
    if (inside <= 0.0f) {
        return {p.x, h, p.y};
    }
    constexpr float e = 0.35f;
    const nu::Vec2 fall{outskirtsHeight(p - nu::Vec2{e, 0.0f}, island) - outskirtsHeight(p + nu::Vec2{e, 0.0f}, island),
                        outskirtsHeight(p - nu::Vec2{0.0f, e}, island) - outskirtsHeight(p + nu::Vec2{0.0f, e}, island)};
    const float slope = glm::length(fall) / (2.0f * e);
    if (slope < 0.5f) {
        return {p.x, h, p.y};
    }
    const float bed = h * 1.15f + 0.9f * wave(p.x * 1.3f, p.y * 1.3f, 28.0f); // the beds dip and bend
    const float layer = grit(bed, 0.5f, 365) - 0.5f;
    const float block = grit(p.x * 0.8f + 17.0f * std::floor(bed), p.y * 0.8f, 366) - 0.5f;
    const float next = grit(p.x * 0.8f + 17.0f * (std::floor(bed) + 1.0f), p.y * 0.8f, 366) - 0.5f;
    const float push = 1.0f * layer + 1.1f * glm::mix(block, next, smooth(0.3f, 0.7f, bed - std::floor(bed)));
    const nu::Vec2 to = p + fall / (slope * 2.0f * e) * (push * inside * smooth(0.5f, 1.6f, slope));
    return {to.x, h, to.y};
}

/// Where a crevice's pocket runs into the land behind the ground: the land lies under its floor there, or it would show inside.
[[nodiscard]] float underCrevices(const nu::Vec2& at, std::span<const MapObject> objects) {
    float most = std::numeric_limits<float>::max();
    for (const MapObject& o : objects) {
        if (o.kind != MapObjectKind::Crevice) {
            continue;
        }
        const nu::Vec2 out{std::sin(glm::radians(o.yaw)), std::cos(glm::radians(o.yaw))};
        const nu::Vec2 d = (at - nu::Vec2{o.position.x, o.position.z}) / std::max(0.1f, o.scale);
        const float along = glm::dot(d, out);
        if (along < -0.3f && along > -4.2f && std::abs(d.x * out.y - d.y * out.x) < 2.2f) {
            most = std::min(most, o.position.y - 0.6f);
        }
    }
    return most;
}

void buildOutskirts(SceneBuilder& out, const IslandShape& island, std::span<const MapObject> objects) {
    nu::Vec2 lo;
    nu::Vec2 hi;
    island.bounds(lo, hi);
    const std::vector<float> xs = gridLines(lo.x - 9.0f, hi.x + 9.0f, 0.62f, 85.0f);
    const std::vector<float> zs = gridLines(lo.y - 9.0f, hi.y + 9.0f, 0.62f, 85.0f);
    const size_t nx = xs.size();
    const size_t nz = zs.size();
    std::vector<float> height(nx * nz);
    std::vector<float> depth(nx * nz); // metres (v1) in from the edge
    const auto row = [&](size_t j) {
        for (size_t i = 0; i < nx; ++i) {
            const nu::Vec2 p{xs[i], zs[j]};
            const float in = island.landDistance(p);
            // It runs on a little under the ground, so no gap opens at the edge.
            float h = in >= 0.0f ? island.height(p) - 0.12f : outskirtsHeight(p, island) - 0.12f * smooth(0.8f, 0.0f, -in);
            if (std::abs(p.x) < 4.4f && p.y < island.wallZ + 0.6f && p.y > island.wallZ - 3.6f) {
                h = -7.0f; // nothing may cross the gate's slot; the threshold and the causeway cover the gap
            }
            const nu::Vec2 den = toDen(p * island.unit);
            if (in < 0.0f && std::abs(den.x) < 7.0f && den.y > -9.0f && den.y < 1.0f) {
                h = std::min(h, -1.0f); // the den has a floor of its own
            }
            if (in < 0.0f) {
                h = std::min(h, underCrevices(p * island.unit, objects) / island.unit);
            }
            height[j * nx + i] = h;
            depth[j * nx + i] = in;
        }
    };
    std::vector<std::future<void>> jobs;
    constexpr size_t kJobs = 8;
    for (size_t k = 0; k < kJobs; ++k) {
        jobs.push_back(std::async(std::launch::async, [&, k] {
            for (size_t j = k; j < nz; j += kJobs) {
                row(j);
            }
        }));
    }
    for (std::future<void>& job : jobs) {
        job.get();
    }
    const auto at = [&](size_t i, size_t j) { return nu::Vec3{xs[i], height[j * nx + i], zs[j]}; };
    const auto normalAt = [&](size_t i, size_t j) {
        const size_t i0 = i > 0 ? i - 1 : i;
        const size_t i1 = std::min(i + 1, nx - 1);
        const size_t j0 = j > 0 ? j - 1 : j;
        const size_t j1 = std::min(j + 1, nz - 1);
        const nu::Vec3 n = glm::cross(at(i, j1) - at(i, j0), at(i1, j) - at(i0, j));
        return glm::normalize(n);
    };
    struct Corner {
        nu::Vec3 at{};
        nu::Vec3 normal{};
        float around = 0.0f; ///< Mean height of the land round it.
        float in = 0.0f;     ///< Metres (v1) in from the ground's edge.
    };
    const auto corner = [&](MeshBuilder& mb, const Corner& c, int axis) {
        const nu::Vec3& p = c.at;
        nu::Vertex v{};
        v.position = p;
        v.normal = c.normal;
        const float tone = 0.7f + 0.5f * wave(p.x * 1.7f, p.z * 1.7f, 9.0f);
        const float ink = inkLevel({p.x, p.z}, island);
        const float wet = smooth(ink + 0.45f, ink - 0.05f, p.y); // darker where Inkin has soaked it
        // The deeper a hole goes, the less of the sky gets down there.
        const float deep = 1.0f - 0.55f * smooth(-0.6f, -4.6f, p.y) * smooth(-1.0f, 1.0f, island.sink({p.x, p.z}));
        // Dirt and shade in the hollows, bare stone on the edges.
        const float worn = std::clamp((p.y - c.around) * 1.5f, -0.45f, 0.22f) * smooth(0.0f, 1.5f, -c.in);
        const float shade = (1.0f + worn) * (1.0f - 0.35f * wet) * deep * (&mb == &out[EnvMat::Rock] ? 0.84f : 1.0f);
        v.color = {nu::Vec3{tone, tone * 0.98f, tone * 0.95f} * shade, 1.0f - 0.55f * wet};
        v.uv = (axis == 1 ? nu::Vec2{p.x, p.z} : axis == 0 ? nu::Vec2{p.z, -p.y} : nu::Vec2{p.x, -p.y}) * (mb.unit / mb.tile);
        v.tangent = {axis == 0 ? 0.0f : 1.0f, 0.0f, axis == 0 ? 1.0f : 0.0f, 1.0f};
        mb.indices.push_back(static_cast<uint32_t>(mb.verts.size()));
        mb.verts.push_back(v);
    };
    const auto quad = [&](const Corner& a, const Corner& b, const Corner& c, const Corner& d) { // round, seen from above
        for (const std::array<const Corner*, 3>& tri : {std::array<const Corner*, 3>{&a, &b, &c}, std::array<const Corner*, 3>{&a, &c, &d}}) {
            const nu::Vec3 n = glm::abs(glm::normalize(glm::cross(tri[1]->at - tri[0]->at, tri[2]->at - tri[0]->at)));
            const bool steep = n.y < 0.80f; // bare rock where earth could not lie
            const int axis = !steep || n.y > std::max(n.x, n.z) ? 1 : n.x > n.z ? 0 : 2;
            for (const Corner* k : tri) {
                corner(out[steep ? EnvMat::Rock : EnvMat::Mud], *k, axis);
            }
        }
    };
    const auto coarse = [&](size_t i, size_t j) {
        const float around = (at(i > 2 ? i - 2 : i, j).y + at(std::min(i + 2, nx - 1), j).y + at(i, j > 2 ? j - 2 : j).y + at(i, std::min(j + 2, nz - 1)).y) * 0.25f;
        return Corner{at(i, j), normalAt(i, j), around, depth[j * nx + i]};
    };
    // The torn sides of a hole need more than one height every 0.8 m. Its cells are cut finer; along the others they keep to their line.
    const auto fine = [&](size_t i, size_t j) {
        return i + 1 < nx && j + 1 < nz && std::min({island.sink({xs[i], zs[j]}), island.sink({xs[i + 1], zs[j]}), island.sink({xs[i], zs[j + 1]}), island.sink({xs[i + 1], zs[j + 1]})}) > -1.5f &&
               std::max({depth[j * nx + i], depth[j * nx + i + 1], depth[(j + 1) * nx + i], depth[(j + 1) * nx + i + 1]}) < -0.05f;
    };
    constexpr int kCut = 4;
    const auto cut = [&](size_t i, size_t j) {
        const bool left = i > 0 && fine(i - 1, j);
        const bool right = fine(i + 1, j);
        const bool above = j > 0 && fine(i, j - 1);
        const bool below = fine(i, j + 1);
        std::array<Corner, (kCut + 1) * (kCut + 1)> c;
        for (int v = 0; v <= kCut; ++v) {
            for (int u = 0; u <= kCut; ++u) {
                const float s = static_cast<float>(u) / static_cast<float>(kCut);
                const float t = static_cast<float>(v) / static_cast<float>(kCut);
                const nu::Vec2 p{glm::mix(xs[i], xs[i + 1], s), glm::mix(zs[j], zs[j + 1], t)};
                const auto h = [&](nu::Vec2 q) { return outskirtsHeight(q, island); };
                constexpr float e = 0.12f;
                Corner& k = c[static_cast<size_t>(v * (kCut + 1) + u)];
                const bool whole = (u % kCut == 0) && (v % kCut == 0);
                const bool onSeam = (u == 0 && !left) || (u == kCut && !right) || (v == 0 && !above) || (v == kCut && !below);
                k.at = {p.x, h(p), p.y};
                if (whole) {
                    k.at.y = height[(j + (v > 0 ? 1 : 0)) * nx + i + (u > 0 ? 1 : 0)];
                } else if (onSeam) {
                    const bool upright = u % kCut == 0;
                    const nu::Vec3 a = upright ? at(i + (u > 0 ? 1 : 0), j) : at(i, j + (v > 0 ? 1 : 0));
                    const nu::Vec3 b = upright ? at(i + (u > 0 ? 1 : 0), j + 1) : at(i + 1, j + (v > 0 ? 1 : 0));
                    k.at.y = glm::mix(a.y, b.y, upright ? t : s);
                }
                const nu::Vec3 torn = tornSide(p, island);
                k.at.x = torn.x;
                k.at.z = torn.z;
                k.normal = glm::normalize(glm::cross(tornSide(p + nu::Vec2{0.0f, e}, island) - tornSide(p - nu::Vec2{0.0f, e}, island),
                                                     tornSide(p + nu::Vec2{e, 0.0f}, island) - tornSide(p - nu::Vec2{e, 0.0f}, island)));
                k.around = 0.25f * (h(p + nu::Vec2{0.5f, 0.0f}) + h(p - nu::Vec2{0.5f, 0.0f}) + h(p + nu::Vec2{0.0f, 0.5f}) + h(p - nu::Vec2{0.0f, 0.5f}));
                k.in = island.landDistance(p);
            }
        }
        for (int v = 0; v < kCut; ++v) {
            for (int u = 0; u < kCut; ++u) {
                const size_t n = static_cast<size_t>(v * (kCut + 1) + u);
                quad(c[n], c[n + kCut + 1], c[n + kCut + 2], c[n + 1]);
            }
        }
    };
    for (size_t j = 0; j + 1 < nz; ++j) {
        for (size_t i = 0; i + 1 < nx; ++i) {
            if (std::min({depth[j * nx + i], depth[j * nx + i + 1], depth[(j + 1) * nx + i], depth[(j + 1) * nx + i + 1]}) > 0.6f) {
                continue; // under the ground
            }
            if (fine(i, j)) {
                cut(i, j);
            } else {
                quad(coarse(i, j), coarse(i, j + 1), coarse(i + 1, j + 1), coarse(i + 1, j));
            }
        }
    }
}

float groundWetness(nu::Vec2 p, const IslandShape& island) {
    const float mud = wave(p.x * 0.9f, p.y * 0.9f, 3.0f);
    return std::clamp(smooth(0.60f, 0.84f, mud) + 0.35f * island.shore(p), 0.0f, 0.93f);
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

/// Merges a kit piece, unless it would stand up into a chain that hangs there.
bool mergeUnder(SceneBuilder& out, const EnvArt& art, const IslandShape& island, const std::string& piece, const nu::Mat4& at, const nu::Vec3& tint, float wet = 0.0f) {
    if (island.headroom({at[3].x, at[3].z}) > at[3].y + 14.0f) {
        return art.merge(piece, at, out, tint, wet);
    }
    SceneBuilder one(kArenaScaleV2);
    art.merge(piece, at, one, tint, wet);
    for (const MeshBuilder& part : one.parts) {
        for (const nu::Vertex& v : part.verts) {
            if (v.position.y > island.headroom({v.position.x, v.position.z}) + 0.35f) {
                return false;
            }
        }
    }
    return art.merge(piece, at, out, tint, wet);
}

/// Merges a kit piece given its size in metres (the builders are in v1 units); a smaller one where a chain leaves no room for it.
void rockAt(SceneBuilder& out, const EnvArt& art, const IslandShape& island, const char* kind, int kinds, int seed, const nu::Vec3& at, float metres,
            const nu::Vec3& tint, float wet = 0.0f, float flat = 1.0f) {
    const std::string name = std::string(kind) + "_" + std::to_string(static_cast<int>(hash01(seed, 301) * 0.999f * static_cast<float>(kinds)));
    for (const float part : {1.0f, 0.6f, 0.35f}) {
        const float s = part * metres / kArenaScaleV2;
        if (mergeUnder(out, art, island, name, placed(at, range(seed, 302, 0.0f, 2.0f * kPi), nu::Vec3{s, s * flat, s}, range(seed, 303, -0.14f, 0.14f), range(seed, 304, -0.14f, 0.14f)),
                       tint * range(seed, 305, 0.82f, 1.1f), wet)) {
            return;
        }
    }
}

/// The southern edge of the ground at `x`, looking south from `from`.
[[nodiscard]] float edgeZ(const IslandShape& island, float x, float from) {
    float z = from;
    while (z < from + 40.0f && island.landDistance({x, z}) > 0.0f) {
        z += 0.1f;
    }
    return z;
}

} // namespace

void buildEdgeRocks(SceneBuilder& out, const EnvArt& art, const IslandShape& island, nu::Vec2 landing, std::span<const MapObject> objects) {
    int id = 0;
    // The way out of a crevice stays open, from its depth to where the Hellhound comes free.
    const auto inCrevice = [&](nu::Vec2 p, float size) {
        return std::any_of(objects.begin(), objects.end(), [&](const MapObject& o) {
            if (o.kind != MapObjectKind::Crevice) {
                return false;
            }
            const nu::Vec2 out{std::sin(glm::radians(o.yaw)), std::cos(glm::radians(o.yaw))};
            const nu::Vec2 d = p * kArenaScaleV2 - nu::Vec2{o.position.x, o.position.z};
            const float along = std::clamp(glm::dot(d, out), -kCreviceDepth * o.scale, kCreviceOut * o.scale);
            return glm::length(d - out * along) < size * 0.5f + 1.9f * o.scale;
        });
    };
    const auto shut = [&](nu::Vec2 p, float size) { // the wall, the den, the crevices, and where he walks (the bridges too)
        return p.y < island.wallZ + 0.4f || inDen(p * kArenaScaleV2, 0.0f) || island.edgeDistance(p) > -0.34f * size / kArenaScaleV2 || inCrevice(p, size);
    };
    // Lowest land under a rock this wide: it is bedded there, and never hangs off a slope.
    const auto bedAt = [&](nu::Vec2 p, float size) {
        float low = outskirtsHeight(p, island);
        for (int k = 0; k < 8; ++k) {
            const float a = 0.7853982f * static_cast<float>(k);
            low = std::min(low, outskirtsHeight(p + nu::Vec2{std::cos(a), std::sin(a)} * (0.38f * size / kArenaScaleV2), island));
        }
        return low;
    };
    const auto lay = [&](nu::Vec2 p, float size, float sink, float flat, float bedded = 1.0f) { // bedded < 1: it breaks out of a slope
        const float s = size / kArenaScaleV2;
        if (shut(p, size)) {
            return;
        }
        const float h = outskirtsHeight(p, island);
        const float ink = inkLevel(p, island);
        if (h < ink - 0.35f * s) {
            return;
        }
        const float y = std::min(h - s * sink, glm::mix(h, bedAt(p, size), bedded) - 0.02f * s);
        const bool big = size > 2.4f; // a boulder blown up that far shows its facets: these are cut finer
        rockAt(out, art, island, big ? "crag" : "rock", big ? 5 : 6, id, {p.x, y, p.y}, size, nu::Vec3{0.95f}, h < ink + 0.5f ? 0.45f : 0.1f, flat);
    };
    // What has come down off the crags, and what grows between it.
    const auto scree = [&](nu::Vec2 p, float size, bool grass) {
        const float h = outskirtsHeight(p, island);
        if (shut(p, size) || h < inkLevel(p, island) + 0.15f || std::abs(outskirtsHeight(p + nu::Vec2{0.3f, 0.3f}, island) - h) > 0.3f) {
            return;
        }
        if (grass) {
            const float s = size / kArenaScaleV2;
            art.merge("grass_" + std::to_string((id & 0x7FFF) % 3), placed({p.x, h - 0.02f, p.y}, range(id, 334, 0.0f, 6.28f), nu::Vec3{s}), out, nu::Vec3{range(id, 335, 0.65f, 1.05f)});
        } else {
            rockAt(out, art, island, "rubble", 3, id, {p.x, bedAt(p, size) - 0.02f, p.y}, size, nu::Vec3{0.72f}, 0.1f);
        }
    };
    for (const GroundEdge& e : island.landEdges()) {
        const float len = glm::length(e.b - e.a);
        const int count = std::max(1, static_cast<int>(std::lround(len / 1.25f)));
        for (int k = 0; k < count; ++k) {
            const nu::Vec2 at = glm::mix(e.a, e.b, (static_cast<float>(k) + hash01(++id, 313)) / static_cast<float>(count));
            const bool atSteps = std::abs(at.x - landing.x) < 4.6f && at.y > landing.y;
            const float side = island.sink(at) > -1.5f ? -8.0f : island.side(at);
            const bool crag = side > 3.0f;
            if (len / static_cast<float>(count) < 0.8f && hash01(id, 314) > len) {
                continue; // short stretches share
            }
            const float floor = island.height(at);
            if (!atSteps && side < -1.0f && floor > 1.0f) { // along a cliff: a broken kerb on its shoulder, rock breaking out below
                const float size = range(id, 311, 0.7f, 1.5f);
                const nu::Vec2 p = at + e.out * (size * 0.40f / kArenaScaleV2 + 0.06f);
                if (!shut(p, size) && hash01(id, 317) < 0.86f) {
                    rockAt(out, art, island, "rock", 6, id, {p.x, std::min(floor, outskirtsHeight(p, island) + 0.3f) - 0.22f * size / kArenaScaleV2, p.y}, size, nu::Vec3{0.95f}, 0.1f, 1.25f);
                }
                if (hash01(id, 318) < 0.5f) {
                    const float below = range(id, 319, 2.6f, 4.6f);
                    lay(at + e.out * (below * 0.5f / kArenaScaleV2 + range(id, 320, 0.5f, 1.6f)), below, 0.2f, 1.3f);
                }
                continue;
            }
            for (int s = 0; s < 3 && !atSteps && side > 1.0f; ++s) {
                const int stone = id * 5 + s;
                if (hash01(stone, 331) < 0.5f) {
                    const int keep = id;
                    id = stone + 40000;
                    scree(at + e.out * range(stone, 332, 0.25f, 1.7f), s == 0 ? range(stone, 333, 0.5f, 1.0f) : range(stone, 333, 0.7f, 1.2f), s > 0);
                    id = keep;
                }
            }
            if (!atSteps) { // a kerb of split stone
                const float size = range(id, 311, 0.9f, crag ? 2.6f : 1.9f);
                lay(at + e.out * (size * 0.42f / kArenaScaleV2 + 0.12f), size, 0.10f, 0.75f);
            }
            if (hash01(id, 315) < (crag ? 0.62f : 0.42f)) { // and bigger ones behind it
                const float size = crag ? range(id, 316, 2.6f, 6.4f) : range(id, 316, 0.8f, 3.2f);
                lay(at + e.out * (size * 0.5f / kArenaScaleV2 + range(id, 312, 0.6f, crag ? 4.0f : 6.0f)), size, crag ? 0.36f : 0.10f, crag ? 1.15f : 1.0f);
            }
        }
    }
    nu::Vec2 lo;
    nu::Vec2 hi;
    island.bounds(lo, hi);
    // The crags' own rock, breaking through their slopes and crowning them.
    constexpr float kApart = 2.3f;
    id = 60000;
    for (float z = island.wallZ + 2.0f; z < hi.y + 9.0f; z += kApart) {
        for (float x = lo.x - 9.0f; x < hi.x + 9.0f; x += kApart) {
            ++id;
            const nu::Vec2 p{x + range(id, 341, -0.8f, 0.8f), z + range(id, 342, -0.8f, 0.8f)};
            const float d = -island.landDistance(p);
            if (d < 1.8f || d > 11.0f || island.side(p) / island.unit < 1.8f || island.sink(p) > 0.0f) {
                continue;
            }
            const float h = outskirtsHeight(p, island);
            float around = 0.0f;
            float least = h;
            float most = h;
            for (int k = 0; k < 8; ++k) {
                const float a = 0.7853982f * static_cast<float>(k);
                const float there = outskirtsHeight(p + nu::Vec2{std::cos(a), std::sin(a)} * 1.8f, island);
                around += there / 8.0f;
                least = std::min(least, there);
                most = std::max(most, there);
            }
            const bool top = h - around > 0.22f;
            if (top ? hash01(id, 343) > 0.7f : most - least < 1.3f || hash01(id, 343) > 0.62f) {
                continue; // it lies too flat for bare rock
            }
            lay(p, range(id, 344, 3.2f, 6.6f), top ? 0.34f : 0.12f, range(id, 345, 0.62f, 1.05f), top ? 0.9f : 0.5f);
        }
    }
    // A hole: rock breaking out of its torn sides, rubble on the shelves, needles standing in the ink.
    id = 90000;
    nu::Vec2 middle{0.0f};
    float deepest = 0.0f;
    constexpr float kEvery = 1.05f;
    for (float z = island.wallZ + 2.0f; z < hi.y + 9.0f && !island.field->sink.empty(); z += kEvery) {
        for (float x = lo.x - 9.0f; x < hi.x + 9.0f; x += kEvery) {
            ++id;
            const nu::Vec2 p{x + range(id, 351, -0.5f, 0.5f), z + range(id, 352, -0.5f, 0.5f)};
            const float in = island.sink(p);
            if (in < 0.0f || island.landDistance(p) > -0.5f) {
                continue;
            }
            if (in > deepest) {
                deepest = in;
                middle = p;
            }
            const float h = outskirtsHeight(p, island);
            const float ink = inkLevel(p, island);
            float least = h;
            float most = h;
            for (int k = 0; k < 6; ++k) {
                const float a = 1.0471976f * static_cast<float>(k);
                const float there = outskirtsHeight(p + nu::Vec2{std::cos(a), std::sin(a)} * 0.7f, island);
                least = std::min(least, there);
                most = std::max(most, there);
            }
            const float pick = hash01(id, 353);
            if (h < ink + 0.4f && h > ink - 1.0f && pick < 0.13f) {
                const float size = range(id, 354, 1.0f, 2.1f);
                rockAt(out, art, island, "crag", 5, id, {p.x, h - 0.25f, p.y}, size, nu::Vec3{0.72f}, 0.5f, range(id, 355, 2.2f, 4.2f));
            } else if (most - least > 1.1f && pick < 0.74f) {
                const float size = range(id, 356, 1.6f, 4.6f);
                lay(p, size, 0.24f, range(id, 357, 0.75f, 1.5f), 0.35f);
            } else if (most - least < 0.8f && h > ink && pick < 0.38f) {
                rockAt(out, art, island, pick < 0.17f ? "rubble" : "rock", pick < 0.17f ? 3 : 6, id, {p.x, least - 0.03f, p.y}, range(id, 358, 0.6f, 1.7f), nu::Vec3{0.78f}, h < ink + 0.8f ? 0.45f : 0.15f);
            }
        }
    }
    if (deepest > 0.0f) { // what the spit was named for goes on down there, and somebody's cart went after it
        const float ink = island.field->sinkInk / island.unit;
        const float s = 1.0f / kArenaScaleV2;
        art.merge("ribs_0", placed({middle.x + 0.8f, ink - 0.9f, middle.y - 0.6f}, 0.7f, nu::Vec3{s}, 0.20f, -0.12f), out, nu::Vec3{0.62f}, 0.25f);
        art.merge("ribs_1", placed({middle.x - 1.6f, ink - 1.3f, middle.y + 1.7f}, 0.95f, nu::Vec3{s * 0.92f}, 0.34f, 0.16f), out, nu::Vec3{0.55f}, 0.3f);
        for (int k = 0; k < 40; ++k) {
            const float a = 0.4f * static_cast<float>(k);
            const nu::Vec2 p = middle + nu::Vec2{std::cos(a), std::sin(a)} * (2.6f + 0.09f * static_cast<float>(k));
            if (const float h = outskirtsHeight(p, island); h > ink - 0.3f && h < ink + 0.6f) {
                art.merge("cart", placed({p.x, h - 0.15f, p.y}, a + 1.2f, nu::Vec3{s}, 0.55f, 0.35f), out, nu::Vec3{0.6f}, 0.4f);
                break;
            }
        }
    }
    // Loose boulders further out, thinning into the mist.
    for (int k = 0; k < 460; ++k) {
        const nu::Vec2 p{range(k, 321, lo.x - 26.0f, hi.x + 26.0f), range(k, 322, island.wallZ + 3.0f, hi.y + 20.0f)};
        const float d = -island.landDistance(p);
        if (d < 5.0f || inDen(p * kArenaScaleV2, 3.0f) || island.sink(p) > 0.0f || hash01(k, 324) > smooth(30.0f, 6.0f, d)) {
            continue;
        }
        id = k + 20000;
        lay(p, range(k, 323, 1.2f, 4.6f), 0.12f, 1.0f);
    }
}

namespace {

/// How the ground tilts at `p`: metres per metre along x and z.
[[nodiscard]] nu::Vec2 slopeAt(const GroundQuery& ground, nu::Vec2 p) {
    constexpr float e = 0.35f;
    return nu::Vec2{ground.height(p + nu::Vec2{e, 0.0f}) - ground.height(p - nu::Vec2{e, 0.0f}),
                    ground.height(p + nu::Vec2{0.0f, e}) - ground.height(p - nu::Vec2{0.0f, e})} / (2.0f * e);
}

[[nodiscard]] float steepAt(const GroundQuery& ground, nu::Vec2 p) {
    return glm::length(slopeAt(ground, p));
}

} // namespace

std::vector<SoilPatch> soilPatches(const IslandShape& island, nu::Vec2 landing, const GroundQuery& ground) {
    std::vector<SoilPatch> out;
    const int tries = spread(island, 670);
    for (int k = 0; k < tries; ++k) { // along the edges and the wall's foot, a few out in the open
        const nu::Vec2 p = spotIn(island, k, 61);
        const float in = island.landDistance(p);
        if (in < 0.45f) {
            continue;
        }
        const bool likely = in < 4.0f || p.y < island.wallZ + 2.0f;
        const float radius = range(k, 67, 0.26f, likely ? 0.62f : 0.46f);
        const bool lane = std::abs(p.x - landing.x) < 3.0f && std::abs(p.y - landing.y) < 4.0f; // the opening shot
        const bool gateway = std::abs(p.x) < 3.2f && p.y < island.wallZ + 2.4f;
        if (lane || gateway || ground.keepClear(p, radius + 0.1f) || ground.occupied(p, radius * 0.7f) ||
            groundWetness(p, island) > 0.45f || steepAt(ground, p) > 0.5f || hash01(k, 63) > (likely ? 0.72f : 0.22f)) {
            continue;
        }
        const bool crowded = std::any_of(out.begin(), out.end(), [&](const SoilPatch& o) {
            return glm::length(o.at - p) < (o.radius + radius) * 0.8f;
        });
        if (!crowded) {
            out.push_back({p, radius, k});
        }
    }
    return out;
}

void buildSoilPatch(SceneBuilder& out, const EnvArt& art, const SoilPatch& patch, float y, int tufts, float wet) {
    constexpr int kRings = 5;
    constexpr int kSpokes = 18;
    MeshBuilder& mud = out[EnvMat::Mud];
    const int seed = patch.seed;
    const float height = std::min(0.05f, 0.022f + 0.05f * patch.radius);
    const float phase = range(seed, 641, 0.0f, 6.28f);
    // An uneven outline, a rounded top, and a rim that dips under the ground, so it has no hard edge.
    const auto rim = [&](float a) {
        return patch.radius * (1.0f + 0.16f * std::sin(a * 2.0f + phase) + 0.10f * std::sin(a * 3.0f - phase * 1.7f) +
                               0.07f * std::sin(a * 7.0f + phase * 2.3f));
    };
    const auto top = [&](float t, float a) { // t: 0 centre .. 1 rim
        const float lumps = 0.28f * std::sin(a * 3.0f + phase + t * 4.0f) * t + 0.14f * std::sin(a * 5.0f - t * 9.0f + phase);
        return y - 0.016f + (height + 0.016f) * std::pow(std::max(0.0f, 1.0f - t * t), 0.8f) * (1.0f + lumps * (1.0f - t));
    };
    const auto at = [&](float t, float a) {
        const float r = rim(a) * t;
        return nu::Vec3{patch.at.x + std::cos(a) * r, top(t, a), patch.at.y + std::sin(a) * r};
    };
    const uint32_t base = static_cast<uint32_t>(mud.verts.size());
    const float tone = range(seed, 642, 0.85f, 1.1f);
    for (int j = 0; j <= kRings; ++j) {
        const float t = static_cast<float>(j) / kRings;
        for (int i = 0; i < kSpokes; ++i) {
            const float a = static_cast<float>(i) / kSpokes * 2.0f * kPi;
            const nu::Vec3 p = at(t, a);
            const nu::Vec3 along = at(t, a + 0.1f) - at(t, a - 0.1f);
            const nu::Vec3 outward = at(t + 0.06f, a) - at(std::max(0.0f, t - 0.06f), a);
            nu::Vec3 n = glm::cross(along, outward);
            n = glm::dot(n, n) > 1.0e-14f && j > 0 ? glm::normalize(n) : nu::Vec3{0.0f, 1.0f, 0.0f};
            nu::Vertex v{};
            v.position = p;
            v.normal = n.y < 0.0f ? -n : n;
            v.uv = nu::Vec2{p.x, p.z} * (mud.unit / mud.tile * 2.3f); // finer than the gravel around it
            v.tangent = {1.0f, 0.0f, 0.0f, 1.0f};
            const float dark = tone * (0.60f + 0.25f * t); // richest in the middle, nearer the ground's grey at the rim
            v.color = {dark * 1.12f, dark * 0.92f, dark * 0.70f, 1.0f - wet};
            mud.verts.push_back(v);
        }
    }
    for (uint32_t j = 0; j < kRings; ++j) {
        for (uint32_t i = 0; i < kSpokes; ++i) {
            const uint32_t a = base + j * kSpokes + i;
            const uint32_t b = base + j * kSpokes + (i + 1) % kSpokes;
            mud.indices.insert(mud.indices.end(), {a, b, a + kSpokes, b, b + kSpokes, a + kSpokes}); // seen from above
        }
    }
    for (int c = 0; c < 9; ++c) { // crumbs of it around the rim
        const int id = seed * 11 + c;
        const float a = range(id, 643, 0.0f, 6.28f);
        const float t = range(id, 644, 0.55f, 1.12f);
        const float s = range(id, 645, 0.03f, 0.075f);
        const nu::Vec3 p = at(std::min(t, 1.0f), a) + nu::Vec3{std::cos(a), 0.0f, std::sin(a)} * (std::max(0.0f, t - 1.0f) * patch.radius);
        mud.stone(placed({p.x, std::max(p.y, y) + s * 0.15f, p.z}, a * 3.0f, {s * 1.3f, s * 0.75f, s}), nu::Vec3{0.72f, 0.64f, 0.54f} * tone, id, wet);
    }
    for (int g = 0; g < tufts; ++g) { // the tallest in the middle, all rooted inside the earth
        const int id = seed * 7 + g;
        const float a = range(id, 646, 0.0f, 6.28f);
        const float t = g == 0 ? range(id, 647, 0.0f, 0.15f) : range(id, 647, 0.25f, 0.62f);
        const nu::Vec3 p = at(t, a);
        const float s = range(id, 64, 0.55f, 0.85f) * (g == 0 ? 1.3f : 1.0f) / kArenaScaleV2;
        art.merge("grass_" + std::to_string((id & 0x7FFF) % 3), placed({p.x, p.y - 0.004f, p.z}, range(id, 65, 0.0f, 6.28f), nu::Vec3{s}), out,
                  nu::Vec3{range(id, 66, 0.7f, 1.15f)});
    }
}

void buildPaving(SceneBuilder& out, const IslandShape& island, nu::Vec2 landing, bool withLanding,
                 const GroundQuery& ground, std::span<const SoilPatch> soil) {
    constexpr float kCell = 0.92f;
    constexpr float kGap = 0.035f;
    // The spawn landing: one big level slab with a clear margin of whole slabs around it. It has
    // its own collider (buildArenaGround), so he stands on it, not in it.
    constexpr nu::Vec2 kLandingHalf = kSpawnLandingHalf;
    MeshBuilder& slate = out[EnvMat::Slate];
    withLanding = withLanding && island.landDistance(landing) > 0.0f;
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
    nu::Vec2 lo;
    nu::Vec2 hi;
    island.bounds(lo, hi);
    const int i0 = static_cast<int>(std::floor(lo.x / kCell));
    const int i1 = static_cast<int>(std::ceil(hi.x / kCell));
    const int j0 = static_cast<int>(std::floor(island.wallZ / kCell));
    const int j1 = static_cast<int>(std::ceil(hi.y / kCell));
    std::vector<nu::Vec2> poly;
    for (int j = j0; j <= j1; ++j) {
        for (int i = i0; i <= i1; ++i) {
            const int id = (j + 500) * 211 + i;
            const nu::Vec2 c = site(i, j);
            if (island.landDistance(c) < 0.55f || ground.keepClear(c, kCell * 0.62f)) {
                continue;
            }
            const float paved = island.paved(c);
            if (hash01(id, 118) > paved * 1.6f) {
                continue; // nobody ever paved here, or it is long gone
            }
            if (withLanding && std::abs(c.x - landing.x) < kLandingHalf.x + kCell * 0.5f && std::abs(c.y - landing.y) < kLandingHalf.y + kCell * 0.5f) {
                continue; // under the landing slab
            }
            const bool nearLanding = withLanding && glm::length((c - landing) / nu::Vec2{3.4f, 3.2f}) < 1.0f;
            const float mud = nearLanding ? 0.0f : wave(c.x * 0.9f, c.y * 0.9f, 3.0f);
            if (!nearLanding && (mud > range(id, 103, 0.60f, 0.74f) * std::min(1.0f, 0.45f + 0.55f * paved) || hash01(id, 104) < 0.07f)) {
                continue; // broken paving: mud shows through
            }
            if (std::any_of(soil.begin(), soil.end(), [&](const SoilPatch& s) { return glm::length(s.at - c) < 0.5f + 0.3f * s.radius; })) {
                continue; // earth and grass have taken its place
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
            const float shore = island.shore(c);
            const float sunken = smooth(-0.1f, -1.0f, ground.height(c) - island.height(c)); // basin floors: ink-stained
            const nu::Vec2 tilt = glm::clamp(slopeAt(ground, c), nu::Vec2{-0.7f}, nu::Vec2{0.7f});
            tone *= (1.0f - 0.2f * shore) * (1.0f - 0.35f * sunken);
            const float warm = range(id, 111, -0.035f, 0.035f);
            const nu::Vec3 color{tone * (1.0f + warm), tone, tone * (1.0f - warm)};
            BlockStyle style;
            style.seed = id;
            style.bevel = 0.022f;
            style.wet = std::clamp(groundWetness(c, island) * 0.62f + 0.35f * sunken, 0.0f, 0.7f);
            const auto lay = [&](const std::vector<nu::Vec2>& outline, int salt) {
                const float lean = nearLanding ? 0.004f : 0.022f;
                slate.slab(outline, top - (salt > 0 ? 0.008f : 0.0f), tilt + nu::Vec2{range(id, 107 + salt, -lean, lean), range(id, 117 + salt, -lean, lean)}, 0.15f, color, style);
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

void buildLitter(SceneBuilder& out, const EnvArt& art, const IslandShape& island, nu::Vec2 landing, const GroundQuery& ground,
                 std::span<const SoilPatch> soil) {
    const auto lane = [&](nu::Vec2 p) { return std::abs(p.x - landing.x) < 3.0f && std::abs(p.y - landing.y) < 4.0f; }; // the opening shot
    const int pebbles = spread(island, 2400);
    for (int k = 0; k < pebbles; ++k) { // pebbles and chips, most of them where the paving has gone
        const nu::Vec2 p = spotIn(island, k, 51);
        if (island.landDistance(p) < 0.35f) {
            continue;
        }
        const float mud = wave(p.x * 0.9f, p.y * 0.9f, 3.0f);
        if (lane(p) || ground.keepClear(p, 0.25f) || hash01(k, 53) > 0.3f + mud + 0.4f * (1.0f - island.paved(p))) {
            continue;
        }
        const float s = range(k, 54, 0.05f, 0.13f) * (hash01(k, 55) < 0.08f ? 1.9f : 1.0f);
        const float tone = range(k, 56, 0.6f, 1.15f);
        const bool pale = hash01(k, 57) < 0.45f;
        out[pale ? EnvMat::Limestone : EnvMat::Rock].stone(placed({p.x, ground.height(p) + s * 0.12f, p.y}, range(k, 58, 0.0f, 6.28f),
                                                                  {s * range(k, 59, 0.9f, 1.6f), s * range(k, 60, 0.5f, 0.85f), s}),
                                                           nu::Vec3{tone * (pale ? 0.75f : 1.25f)}, k, groundWetness(p, island) * 0.5f);
    }
    for (const SoilPatch& patch : soil) { // dead grass, where earth has gathered
        const int tufts = 1 + static_cast<int>(patch.radius * 6.0f * range(patch.seed, 68, 0.6f, 1.2f));
        buildSoilPatch(out, art, patch, ground.height(patch.at), tufts, groundWetness(patch.at, island) * 0.6f);
    }
    const int spills = spread(island, 72);
    for (int k = 0; k < spills; ++k) { // small spills of broken stone against the wall and out on the mud
        nu::Vec2 p = spotIn(island, k, 71);
        if (k < 36) {
            p.x = range(k, 71, -36.0f, 36.0f);
            p.y = island.wallZ + range(k, 73, 0.25f, 0.8f);
        }
        if (lane(p) || (p.y < 0.0f && std::abs(p.x) < 3.4f) || island.landDistance(p) < 0.1f || ground.keepClear(p, 0.7f)) {
            continue;
        }
        rockAt(out, art, island, "rubble", 3, k + 4000, {p.x, ground.height(p) - 0.03f, p.y}, range(k, 74, 0.35f, 0.62f), nu::Vec3{0.9f}, 0.1f);
    }
}

void buildVeins(MeshBuilder& out, const IslandShape& island, const GroundQuery& ground) {
    std::vector<GroundEdge> shore = island.landEdges();
    std::erase_if(shore, [&](const GroundEdge& e) { return island.shore(e.a - e.out * 0.8f) < 0.5f; });
    const int count = shore.empty() ? 0 : 44;
    for (int v = 0; v < count; ++v) {
        const GroundEdge& e = shore[static_cast<size_t>(hash01(v, 41) * 0.999f * static_cast<float>(shore.size()))];
        nu::Vec2 p = glm::mix(e.a, e.b, hash01(v, 42));
        const nu::Vec2 dir = -e.out;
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
            if (k > 0 && !ground.keepClear(p, 0.3f) && island.landDistance(p) > 0.0f) {
                const float y = ground.height(p) + 0.032f; // over the slabs: it runs across them
                out.quad({left.x, y, left.y}, {right.x, y, right.y}, {r.x, y, r.y}, {l.x, y, l.y}, nu::Vec3{0.007f, 0.008f, 0.010f}, 1.0f);
            }
            left = l;
            right = r;
            p += d * 0.24f;
        }
    }
}

void buildShore(SceneBuilder& out, const EnvArt& art, const IslandShape& island, nu::Vec2 landing) {
    MeshBuilder& stone = out[EnvMat::Limestone];
    // Steps down into Inkin below the spawn, cracked and partly gone.
    const float top = edgeZ(island, landing.x, landing.y) - 1.2f;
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
            const nu::Mat4 m = placed({landing.x + static_cast<float>(b) * w + range(id, 132, -0.05f, 0.05f), y - 0.6f, z + 0.31f},
                                      range(id, 133, -0.04f, 0.04f), nu::Vec3{1.0f}, range(id, 134, -0.03f, 0.05f));
            stone.block(m, {w - 0.03f, 1.2f, 0.68f}, nu::Vec3{range(id, 135, 0.75f, 0.98f) * (1.0f - 0.05f * static_cast<float>(k))}, style);
        }
    }
    // A collapsed slab pier, east of the steps, sliding under the ink: two slabs abreast.
    const float pier = landing.x + 7.5f;
    for (int k = 0; k < 12; ++k) {
        const int row = k / 2;
        const float side = k % 2 == 0 ? -1.0f : 1.0f;
        const float x = pier + side * 0.85f + range(k, 141, -0.12f, 0.12f);
        const float z = edgeZ(island, pier, landing.y) - 0.8f + static_cast<float>(row) * 1.75f + side * 0.2f;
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
    int id = 0;
    for (const GroundEdge& e : island.landEdges()) {
        const nu::Vec2 at = (e.a + e.b) * 0.5f;
        if (hash01(++id, 158) > 0.30f * glm::length(e.b - e.a) || island.shore(at - e.out * 0.8f) < 0.6f || std::abs(at.x - landing.x) < 3.0f) {
            continue;
        }
        const nu::Vec2 p = at + e.out * range(id, 152, 1.4f, 7.0f);
        if (island.edgeDistance(p) > -1.0f) {
            continue;
        }
        const float s = range(id, 153, 1.0f, 1.35f) / kArenaScaleV2;
        art.merge("post_" + std::to_string(id % 3), placed({p.x, -1.35f + range(id, 154, -0.35f, 0.25f), p.y}, range(id, 157, 0.0f, 6.28f), nu::Vec3{s}, range(id, 156, -0.26f, 0.26f)),
                  out, nu::Vec3{range(id, 155, 0.75f, 1.1f)}, 0.15f);
    }
}

void buildDistantRuins(SceneBuilder& out, const EnvArt& art, const IslandShape& island) {
    // Column groups and lone shafts standing in the mist all round, like the colonnades fading out at
    // the reference's far left.
    nu::Vec2 lo;
    nu::Vec2 hi;
    island.bounds(lo, hi);
    for (int g = 0; g < 150; ++g) {
        const nu::Vec2 c{range(g, 161, lo.x - 24.0f, hi.x + 24.0f), range(g, 162, island.wallZ + 5.0f, hi.y + 12.0f)};
        const float d = -island.landDistance(c);
        if (d < 8.0f || d > 26.0f || inDen(c * kArenaScaleV2, 9.0f) || island.sink(c) > -4.0f || hash01(g, 170) > 0.6f) {
            continue; // the den's bluff stands alone, and nothing grows through the wall
        }
        float ground = outskirtsHeight(c, island);
        bool level = ground > -3.0f;
        for (const nu::Vec2& o : {nu::Vec2{3.0f, 0.0f}, nu::Vec2{-3.0f, 0.0f}, nu::Vec2{0.0f, 3.0f}, nu::Vec2{0.0f, -3.0f}}) {
            const float h = outskirtsHeight(c + o, island);
            level = level && std::abs(h - ground) < 1.1f;
            ground = std::min(ground, h);
        }
        if (!level) {
            continue;
        }
        const float yaw = range(g, 164, 0.0f, kPi);
        const nu::Vec2 along{std::cos(yaw), -std::sin(yaw)};
        const float s = 1.0f / kArenaScaleV2;
        if (hash01(g, 169) < 0.6f) {
            mergeUnder(out, art, island, "far_arch", placed({c.x, ground - 0.25f, c.y}, yaw, nu::Vec3{s}), nu::Vec3{0.95f});
        }
        const int columns = 1 + static_cast<int>(hash01(g, 163) * 3.0f);
        for (int k = 0; k < columns; ++k) {
            const int id = g * 13 + k;
            const nu::Vec2 p = c + along * (4.4f + static_cast<float>(k) * 2.6f);
            const char* piece = hash01(id, 165) < 0.4f ? "far_stub" : "far_pillar";
            mergeUnder(out, art, island, piece, placed({p.x, ground - 0.3f, p.y}, range(id, 166, 0.0f, 6.28f), nu::Vec3{s}, range(id, 167, -0.05f, 0.05f)),
                       nu::Vec3{range(id, 168, 0.8f, 1.0f)});
        }
        for (int k = 0; k < 4; ++k) {
            const int id = g * 13 + k + 500;
            const nu::Vec2 p = c + nu::Vec2{range(id, 171, -4.0f, 4.0f), range(id, 172, -4.0f, 4.0f)};
            rockAt(out, art, island, k % 2 == 0 ? "block" : "rubble", 3, id, {p.x, ground - 0.1f, p.y}, range(id, 173, 1.0f, 1.8f), nu::Vec3{0.9f});
        }
    }
}

void buildGateSlot(SceneBuilder& out, const IslandShape& island) {
    constexpr float kOpen = 0.17f;   // half its width: the doors with their ring pulls, and a hand's breadth
    constexpr float kHalfLong = 2.3f; // the doors' half width; its ends lie under the jambs' plinths
    constexpr float kTop = 0.016f;
    constexpr float kCourse = 0.62f;
    constexpr int kCourses = 10;
    const float mid = island.wallZ - kGateSetback;
    MeshBuilder& stone = out[EnvMat::Limestone];
    MeshBuilder& iron = out[EnvMat::Iron];
    for (int c = 0; c < kCourses; ++c) {
        const float y = kTop - kCourse * (static_cast<float>(c) + 0.5f);
        const float light = std::pow(0.66f, static_cast<float>(c)); // no daylight gets far down
        for (const float side : {-1.0f, 1.0f}) {
            const float deep = c == 0 ? 0.45f : 0.3f;
            float x = -kHalfLong - 0.3f + range(c, 471, -0.3f, 0.0f);
            for (int b = 0; x < kHalfLong + 0.3f; ++b) {
                const int id = 9400 + c * 40 + b + (side > 0.0f ? 20 : 0);
                const float w = range(id, 472, 0.7f, 1.25f);
                BlockStyle style;
                style.seed = id;
                style.bevel = c == 0 ? 0.03f : 0.022f;
                style.jitter = 0.006f;
                style.wet = 0.12f;
                stone.block(placed({x + w * 0.5f, y, mid + side * (kOpen + deep * 0.5f)}, 0.0f, nu::Vec3{1.0f}), {w - 0.015f, kCourse - 0.012f, deep},
                            nu::Vec3{range(id, 473, 0.78f, 0.98f) * light}, style);
                x += w;
            }
            BlockStyle end;
            end.seed = 9390 + c * 2 + (side > 0.0f ? 1 : 0);
            stone.block(placed({side * (kHalfLong + 0.2f), y, mid}, 0.0f, nu::Vec3{1.0f}), {0.4f, kCourse - 0.01f, 0.5f}, nu::Vec3{0.85f * light}, end);
        }
    }
    const float floor = kTop - kCourse * kCourses + 0.05f;
    stone.quad({-kHalfLong, floor, mid + kOpen}, {kHalfLong, floor, mid + kOpen}, {kHalfLong, floor, mid - kOpen}, {-kHalfLong, floor, mid - kOpen}, nu::Vec3{0.0f});
    for (const float side : {-1.0f, 1.0f}) {
        for (int k = 0; k < 4; ++k) { // iron along both lips, in lengths, worn uneven
            const float len = kHalfLong * 0.5f;
            BlockStyle style;
            style.seed = 9480 + k + (side > 0.0f ? 10 : 0);
            style.bevel = 0.008f;
            style.jitter = 0.004f;
            iron.block(placed({-kHalfLong + len * (static_cast<float>(k) + 0.5f), kTop - 0.022f, mid + side * (kOpen + 0.018f)}, 0.0f, nu::Vec3{1.0f}),
                       {len - 0.012f, 0.07f, 0.075f}, nu::Vec3{0.85f}, style);
        }
        for (const float face : {-1.0f, 1.0f}) { // the rails the doors run in, up both jambs and on down
            BlockStyle style;
            style.seed = 9500 + (side > 0.0f ? 1 : 0) + (face > 0.0f ? 2 : 0);
            style.bevel = 0.008f;
            style.jitter = 0.003f;
            iron.block(placed({side * 2.215f, 0.75f, mid + face * 0.14f}, 0.0f, nu::Vec3{1.0f}), {0.08f, 4.3f, 0.05f}, nu::Vec3{0.8f}, style);
        }
    }
}

std::vector<nu::Vec4> buildExitPath(SceneBuilder& out, const EnvArt& art, const IslandShape& island) {
    std::vector<nu::Vec4> crags;
    const float x1 = island.pathMax.x + 0.2f;
    const float zStart = island.wallZ - 0.97f; // behind the gate's slot
    const float zEnd = island.pathMin.y - 0.7f;
    const auto along = [&](float z) { return std::clamp((zStart - z) / (zStart - zEnd), 0.0f, 1.0f); }; // 0 gate .. 1 fall
    const auto wetAt = [&](float z) { return 0.12f + 0.5f * smooth(10.0f, 0.5f, z - zEnd); };         // spray from the fall
    const auto pierAt = [&](float z, float reach) {
        return std::any_of(std::begin(kPathPiers), std::end(kPathPiers), [&](float p) { return std::abs(island.wallZ - p - z) < reach; });
    };

    // The earth the slabs are bedded in: it shows wherever they have gone.
    MeshBuilder& mud = out[EnvMat::Mud];
    for (float z = zStart; z > zEnd + 0.01f;) {
        const float next = std::max(zEnd, z - 1.2f);
        mud.quad({-x1, -0.022f, z}, {x1, -0.022f, z}, {x1, -0.022f, next}, {-x1, -0.022f, next}, nu::Vec3{0.85f}, wetAt(z) * 0.8f);
        z = next;
    }
    // Paving: rows of worn slabs, their tops just under the walking surface (y = 0). Whole at the
    // gate, gappy half way, whole again (and soaked) at the fall.
    int row = 0;
    for (float z = zStart; z > zEnd + 0.01f; ++row) {
        float depth = range(row, 401, 0.62f, 0.95f);
        if (z - depth < zEnd + 0.4f) {
            depth = z - zEnd; // the last row ends where the steps begin
        }
        const float t = along(z);
        const float gone = 0.02f + 0.38f * smooth(0.12f, 0.4f, t) * smooth(0.95f, 0.65f, t);
        float x = -x1;
        int col = 0;
        while (x < x1 - 0.05f) {
            const int id = row * 17 + col++ + 7000;
            float w = range(id, 402, 0.7f, 1.35f);
            if (x1 - x - w < 0.45f) {
                w = x1 - x;
            }
            const nu::Vec3 at{x + w * 0.5f, 0.0f, z - depth * 0.5f};
            if (hash01(id, 408) < gone) {
                if (t < 0.7f && hash01(id, 409) < 0.65f) { // earth and the last of the grass, inside the gap
                    const float radius = std::min(range(id, 410, 0.3f, 0.46f), 0.46f * std::min(w, depth));
                    buildSoilPatch(out, art, {{at.x, at.z}, radius, id}, -0.012f, t < 0.5f ? 1 + id % 3 : id % 2, wetAt(z) * 0.4f);
                }
                x += w;
                continue;
            }
            BlockStyle style;
            style.seed = id;
            style.bevel = 0.035f;
            style.jitter = 0.014f;
            style.wet = std::min(0.62f, wetAt(z));
            const float settle = range(id, 403, 0.0f, 0.02f);
            const float loose = 0.008f + 0.014f * smooth(0.15f, 0.5f, t); // further out they rock in their beds
            out[EnvMat::Slate].block(placed({at.x, 0.012f - settle - 0.15f, at.z}, range(id, 404, -loose, loose) * 1.5f, nu::Vec3{1.0f},
                                            range(id, 405, -loose, loose), range(id, 406, -loose, loose)),
                                     {w - 0.03f, 0.3f, depth - 0.03f}, nu::Vec3{range(id, 407, 0.8f, 1.08f)}, style);
            x += w;
        }
        z -= depth;
    }
    MeshBuilder& stone = out[EnvMat::Limestone];
    // The last of it goes down under the ink in three broken steps.
    for (int k = 0; k < 3; ++k) {
        for (int b = -1; b <= 1; ++b) {
            const int id = 7400 + k * 5 + b;
            const float w = x1 * 2.0f / 3.0f;
            BlockStyle style;
            style.seed = id;
            style.bevel = 0.05f;
            style.jitter = 0.03f;
            style.wet = 0.62f;
            stone.block(placed({static_cast<float>(b) * w, -0.13f * static_cast<float>(k + 1) - 0.6f + range(id, 416, -0.02f, 0.02f), zEnd - 0.31f - 0.6f * static_cast<float>(k)},
                               range(id, 417, -0.04f, 0.04f), nu::Vec3{1.0f}, range(id, 418, -0.05f, 0.02f), range(id, 419, -0.03f, 0.03f)),
                        {w - 0.03f, 1.2f, 0.66f}, nu::Vec3{range(id, 420, 0.6f, 0.78f)}, style);
        }
    }
    for (const float side : {-1.0f, 1.0f}) {
        const int half = side > 0.0f ? 1 : 0;
        // A broken kerb wall: whole near the gate, down to stumps and gaps at the fall.
        float z = island.wallZ - 0.85f;
        int k = 0;
        while (z > zEnd + 0.2f) {
            const int id = 7600 + k++ + half * 300;
            const float len = std::min(range(id, 411, 0.55f, 1.15f), z - zEnd);
            const float t = along(z);
            const float here = z - len * 0.5f;
            z -= len;
            if (pierAt(here, 1.25f) || hash01(id, 418) < 0.30f * smooth(0.2f, 0.5f, t)) {
                continue;
            }
            const int courses = hash01(id, 412) < 0.3f + 0.4f * t ? 1 : 2;
            for (int c = 0; c < courses; ++c) {
                BlockStyle style;
                style.seed = id * 3 + c;
                style.bevel = 0.045f;
                style.jitter = 0.02f;
                style.wet = 0.35f * wetAt(here);
                const float h = c == 0 ? 0.42f : range(id, 413, 0.2f, 0.34f);
                stone.block(placed({side * (x1 + 0.30f), (c == 0 ? 0.0f : 0.40f) + h * 0.5f - 0.03f, here}, range(id + c, 414, -0.03f, 0.03f), nu::Vec3{1.0f}),
                            {0.5f, h, len - 0.03f}, nu::Vec3{range(id + c, 415, 0.72f, 0.98f)}, style);
            }
        }
        // Coursed masonry carrying it, going down into the dark.
        for (int c = 0; c < 4; ++c) {
            float zz = zStart - range(c, 421, 0.0f, 0.3f);
            int b = 0;
            while (zz > zEnd + 0.1f) {
                const int id = 8200 + c * 60 + b++ + half * 400;
                const float len = std::min(range(id, 422, 0.8f, 1.5f), zz - zEnd);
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
        // Piers standing out into the ink, for what the map puts on them.
        for (int p = 0; p < static_cast<int>(std::size(kPathPiers)); ++p) {
            const float middle = island.wallZ - kPathPiers[p];
            for (int c = 0; c < 4; ++c) {
                for (int b = 0; b < 4; ++b) {
                    const int id = 8900 + p * 40 + c * 8 + b + half * 200;
                    BlockStyle style;
                    style.seed = id;
                    style.bevel = 0.05f;
                    style.jitter = 0.018f;
                    style.wet = c == 0 ? 0.1f : 0.35f;
                    const float grow = 0.05f * static_cast<float>(c);
                    const nu::Vec3 at{side * (x1 + 0.52f + 0.98f * static_cast<float>(b % 2) + grow), 0.004f - 0.25f - 0.5f * static_cast<float>(c),
                                      middle + (b < 2 ? -0.56f : 0.56f) * (1.0f + grow)};
                    stone.block(placed(at, range(id, 426, -0.012f, 0.012f), nu::Vec3{1.0f}), {0.97f, 0.49f, 1.10f + grow}, nu::Vec3{range(id, 427, 0.68f, 0.92f) * (1.0f - 0.1f * static_cast<float>(c))}, style);
                }
            }
        }
        // Crags: they close in behind the wall, open out half way, and rise again toward the fall.
        const int kCrags = static_cast<int>(1.15f * (island.wallZ - zEnd));
        for (int r = 0; r < kCrags; ++r) {
            const int id = 19000 + r + half * 500;
            const float t = (static_cast<float>(r) + hash01(id, 434)) / static_cast<float>(kCrags);
            const float open = smooth(0.12f, 0.3f, t) * smooth(0.95f, 0.66f, t);
            if (hash01(id, 435) < 0.45f * open) {
                continue;
            }
            const float size = range(id, 431, 2.8f, 5.6f) * (1.0f - 0.45f * open);
            const float rz = island.wallZ - 1.0f - t * (island.wallZ - zEnd);
            float x = x1 + 0.75f + size * 0.36f + range(id, 432, 0.0f, 2.4f) + open * range(id, 436, 0.6f, 6.0f);
            if (pierAt(rz, 1.2f + size * 0.4f)) {
                x += 1.6f;
            }
            const nu::Vec3 at{side * x, -2.6f + 0.9f * open + range(id, 433, -0.5f, 0.7f), rz};
            rockAt(out, art, island, "rock", 6, id, at, size, nu::Vec3{0.85f}, 0.25f, 1.25f);
            crags.push_back({at, size * 0.5f / kArenaScaleV2});
        }
        for (int r = 0; r < 17; ++r) { // stones awash between them
            const int id = 9300 + r + half * 20;
            rockAt(out, art, island, r % 3 == 0 ? "rubble" : "rock", r % 3 == 0 ? 3 : 6, id,
                   {side * (x1 + range(id, 437, 0.9f, 4.5f)), kInkWaterLevel - range(id, 438, 0.0f, 0.12f), island.wallZ - range(id, 439, 3.0f, kIslandPathLength - 2.0f)},
                   range(id, 440, 0.6f, 1.4f), nu::Vec3{0.85f}, 0.45f);
        }
        // The cliffs the ink pours between, and the rock face running on into the mist.
        for (int r = 0; r < 11; ++r) {
            const int id = 9100 + r + half * 50;
            const float up = static_cast<float>(r % 6) * 1.7f - 2.0f;
            const float size = range(id, 441, 4.2f, 6.5f);
            const float x = side * (5.1f + size * 0.28f + (r >= 6 ? 2.6f : 0.0f) + range(id, 442, 0.0f, 0.7f));
            const nu::Vec3 at{x, up, island.fallZ - 0.85f - range(id, 443, 0.0f, 1.2f)};
            rockAt(out, art, island, "rock", 6, id, at, size, nu::Vec3{0.78f}, 0.4f, 1.15f);
        }
        for (int r = 0; r < 5; ++r) { // and behind its edges, so no sky shows through them
            const int id = 9280 + r + half * 10;
            rockAt(out, art, island, "rock", 6, id, {side * range(id, 453, 4.0f, 5.2f), 1.9f * static_cast<float>(r) - 0.6f, island.fallZ - 2.9f}, range(id, 454, 4.6f, 5.6f),
                   nu::Vec3{0.6f}, 0.5f, 1.15f);
        }
        for (int r = 0; r < 12; ++r) {
            const int id = 9170 + r + half * 15;
            const float out2 = 9.0f + 1.6f * static_cast<float>(r);
            rockAt(out, art, island, "rock", 6, id, {side * out2, range(id, 444, -1.5f, 4.5f) - 0.12f * out2, island.fallZ - range(id, 445, 0.0f, 3.0f) + 0.15f * out2},
                   range(id, 446, 6.5f, 10.0f), nu::Vec3{0.72f}, 0.3f, 1.2f);
        }
        for (int r = 0; r < 6; ++r) { // a second row closes the gaps in it
            const int id = 9340 + r + half * 10;
            const float out2 = 8.0f + 2.4f * static_cast<float>(r);
            rockAt(out, art, island, "rock", 6, id, {side * out2, range(id, 455, 1.6f, 2.8f), island.fallZ - 4.4f + 0.15f * out2}, range(id, 456, 7.5f, 9.0f), nu::Vec3{0.65f}, 0.3f, 1.2f);
        }
        for (int r = 0; r < 10; ++r) { // and the high ground it all comes down from: he sees it from the far end of the causeway
            const int id = 9380 + r + half * 10;
            const float out2 = 1.8f + 4.2f * static_cast<float>(r) + range(id, 457, -0.8f, 0.8f);
            const float up = 9.4f - 0.0062f * out2 * out2 + range(id, 458, -1.1f, 1.1f);
            rockAt(out, art, island, "rock", 6, id, {side * out2, up * 0.62f, island.fallZ - 8.5f + 0.10f * out2}, range(id, 459, 12.0f, 15.5f), nu::Vec3{0.62f}, 0.25f, 1.25f);
        }
        // Rocks the fall breaks on.
        for (int r = 0; r < 5; ++r) {
            const int id = 9250 + r + half * 10;
            rockAt(out, art, island, "rock", 6, id, {side * range(id, 447, 2.5f, 5.6f), kInkWaterLevel + range(id, 448, -0.15f, 0.1f), island.fallZ + range(id, 449, 0.3f, 1.8f)},
                   range(id, 450, 0.9f, 2.3f), nu::Vec3{0.6f}, 0.7f, 0.8f);
        }
    }
    for (int r = 0; r < 6; ++r) { // the ends of the lip, where the sheet comes out from between the cliffs
        const float side = r % 2 == 0 ? 1.0f : -1.0f;
        rockAt(out, art, island, "rock", 6, 9220 + r, {side * (4.5f + 0.8f * static_cast<float>(r / 2)), 8.9f - 0.55f * static_cast<float>(r / 2), island.fallZ - 0.75f + 0.3f * static_cast<float>(r / 2)},
               3.0f + 0.25f * static_cast<float>(r % 3), nu::Vec3{0.72f}, 0.45f);
    }
    for (int r = 0; r < 8; ++r) { // the lip above, far enough back that the fall hangs clear
        const int id = 9200 + r;
        rockAt(out, art, island, "rock", 6, id, {-4.9f + 1.4f * static_cast<float>(r), 7.6f + range(id, 451, -0.3f, 0.6f), island.fallZ - 2.15f}, range(id, 452, 3.6f, 5.2f), nu::Vec3{0.75f}, 0.4f);
    }
    // What is left of others who built out here, standing in the ink on both sides.
    struct Relic {
        const char* piece;
        float x, back, yaw, lean;
    };
    constexpr Relic kRelics[] = {{"far_arch", -13.5f, 13.0f, 0.5f, 0.0f},   {"far_pillar", 11.5f, 9.5f, 0.2f, 0.05f}, {"far_stub", 9.0f, 14.0f, 1.0f, -0.10f},
                                 {"far_pillar", 15.5f, 18.5f, 0.7f, -0.09f}, {"far_stub", -9.5f, 20.0f, 0.3f, 0.12f}, {"far_pillar", -18.0f, 7.0f, 0.0f, 0.04f},
                                 {"far_pillar", -10.5f, 27.0f, 0.4f, -0.07f}, {"far_pillar", -14.0f, 30.5f, 0.9f, 0.05f}, {"far_arch", 13.0f, 30.0f, -0.45f, 0.03f},
                                 {"far_stub", 9.0f, 36.5f, 0.6f, 0.14f},      {"far_pillar", -16.5f, 37.5f, 0.1f, 0.11f}, {"far_stub", -9.0f, 40.5f, 1.3f, -0.08f}};
    for (const Relic& r : kRelics) {
        art.merge(r.piece, placed({r.x, kInkWaterLevel - 0.55f, island.wallZ - r.back}, r.yaw, nu::Vec3{1.0f / kArenaScaleV2}, r.lean, r.lean * 0.6f), out, nu::Vec3{0.85f}, 0.1f);
    }
    for (int k = 0; k < 17; ++k) { // the Ferryman's kind of post, long out of use (past the camera's reach)
        const int id = 9600 + k;
        art.merge("post_" + std::to_string(k % 3), placed({(k % 2 == 0 ? -1.0f : 1.0f) * range(id, 461, 7.0f, 10.0f), -1.5f + range(id, 462, -0.4f, 0.1f), island.wallZ - range(id, 463, 9.0f, kIslandPathLength - 3.0f)},
                                                          range(id, 464, 0.0f, 6.28f), nu::Vec3{range(id, 465, 0.9f, 1.2f) / kArenaScaleV2}, range(id, 466, -0.3f, 0.3f)),
                  out, nu::Vec3{range(id, 467, 0.7f, 1.0f)}, 0.2f);
    }
    return crags;
}

namespace {

constexpr float kFallHalfWidth = 5.6f;

/// How far the curtain stands forward of its middle at `u` (0..1 across).
[[nodiscard]] float fallBow(float u, int layer) {
    const float side = u * 2.0f - 1.0f;
    return 0.14f * std::sin(u * 9.0f + static_cast<float>(layer) * 2.0f) + 1.1f * side * side + 0.4f * static_cast<float>(layer);
}

} // namespace

void buildInkFall(MeshBuilder& out) {
    constexpr int kAcross = 28;
    constexpr int kDown = 24;
    constexpr float kLip = 8.6f;
    for (int layer = 0; layer < 2; ++layer) {
        const float half = kFallHalfWidth - 0.7f * static_cast<float>(layer);
        const auto heightAt = [&](int j) { return kLip + (kInkWaterLevel - 0.04f - kLip) * static_cast<float>(j) / kDown; };
        const auto landing = [&](float y) { return smooth(1.9f, 0.0f, y - kInkWaterLevel); };
        const auto at = [&](int i, int j) {
            const float u = static_cast<float>(i) / kAcross;
            const float side = std::abs(u * 2.0f - 1.0f);
            // The lip sags toward the sides, and the sheet comes out from under its rocks.
            const float drop = 1.5f * smooth(0.55f, 1.0f, side) + 0.25f * std::sin(u * 23.0f);
            const float y = heightAt(j) - drop * (1.0f - static_cast<float>(j) / kDown);
            const float over = std::max(0.0f, 1.0f - (heightAt(0) - heightAt(j)) / 4.2f);
            const float land = landing(y);
            // It pours forward over the lip and kicks out where it strikes.
            return nu::Vec3{(u * 2.0f - 1.0f) * half * (1.0f + 0.05f * land - 0.07f * over), y,
                            fallBow(u, layer) * (1.0f - over) - 1.7f * over * over + 0.4f * land * land * land};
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
                    out.verts[base + k].uv = nu::Vec2{p.x + 13.0f * static_cast<float>(layer), kLip - p.y} * out.unit;
                    out.verts[base + k].color = {solid, landing(heightAt(jj[k])), 0.5f * static_cast<float>(1 - layer), 1.0f};
                }
            }
        }
    }
}

void buildInkSeep(MeshBuilder& out, const IslandShape& island) {
    const float half = island.pathMax.x + 0.15f;
    const float zEnd = island.pathMin.y - 0.7f;
    constexpr float kReach = 8.5f;
    constexpr int kRows = 24;
    constexpr int kCols = 6;
    for (int r = 0; r < kRows; ++r) {
        for (int c = 0; c < kCols; ++c) {
            const auto at = [&](int i, int j) {
                return nu::Vec3{half * (2.0f * static_cast<float>(i) / kCols - 1.0f), 0.022f, zEnd + kReach * static_cast<float>(j) / kRows};
            };
            const size_t base = out.verts.size();
            out.quad(at(c, r + 1), at(c + 1, r + 1), at(c + 1, r), at(c, r), nu::Vec3{1.0f});
            for (size_t k = 0; k < 4; ++k) {
                nu::Vertex& v = out.verts[base + k];
                const float back = v.position.z - zEnd;
                v.uv = nu::Vec2{v.position.x, back} * out.unit;
                v.normal = {0.0f, 1.0f, 0.0f};
                v.color = {smooth(half, half - 0.25f, std::abs(v.position.x)), 1.0f - back / kReach, 1.0f, 1.0f};
            }
        }
    }
}

void buildInkChurn(MeshBuilder& out) {
    constexpr int kAcross = 28;
    constexpr int kOut = 12;
    constexpr float kBack = 0.9f; // starts behind the curtain
    constexpr float kReach = 5.2f;
    const auto at = [&](int i, int j) {
        const float u = static_cast<float>(i) / kAcross;
        const float d = -kBack + (kReach + kBack) * static_cast<float>(j) / kOut;
        return nu::Vec3{(u * 2.0f - 1.0f) * (kFallHalfWidth + 0.35f + 0.3f * std::max(0.0f, d)), kInkWaterLevel + 0.02f, fallBow(u, 0) + 0.4f + d};
    };
    for (int j = 0; j < kOut; ++j) {
        for (int i = 0; i < kAcross; ++i) {
            const size_t base = out.verts.size();
            out.quad(at(i, j), at(i, j + 1), at(i + 1, j + 1), at(i + 1, j), nu::Vec3{1.0f});
            const int ii[4] = {i, i, i + 1, i + 1};
            const int jj[4] = {j, j + 1, j + 1, j};
            for (size_t k = 0; k < 4; ++k) {
                const float u = static_cast<float>(ii[k]) / kAcross;
                const float d = -kBack + (kReach + kBack) * static_cast<float>(jj[k]) / kOut;
                out.verts[base + k].uv = nu::Vec2{out.verts[base + k].position.x, d} * out.unit;
                out.verts[base + k].normal = {0.0f, 1.0f, 0.0f};
                out.verts[base + k].color = {smooth(0.0f, 0.12f, std::min(u, 1.0f - u)), 1.0f - smooth(0.0f, kReach, std::max(0.0f, d)), 0.25f, 1.0f};
            }
        }
    }
}

} // namespace nine
