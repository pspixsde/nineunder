#include "navigation.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <utility>

namespace nine {
namespace {

constexpr float kSqrt2 = 1.41421356f;
constexpr int kDropReach = 4;       ///< Cells from the edge to where it lands...
constexpr float kDropFar = 2.3f;    ///< ...and metres.
constexpr float kDropCost = 3.0f;   ///< Cells of walk a jump is worth, whatever its height: a ramp close by is as good.

[[nodiscard]] float octile(int ax, int az, int bx, int bz) {
    const float dx = static_cast<float>(std::abs(ax - bx));
    const float dz = static_cast<float>(std::abs(az - bz));
    return std::max(dx, dz) + (kSqrt2 - 1.0f) * std::min(dx, dz);
}

} // namespace

bool navCanStep(const NavGrid& grid, int ax, int az, int bx, int bz) {
    if (!grid.passable(ax, az, bx, bz)) {
        return false;
    }
    if (ax != bx && az != bz) { // diagonal: both side cells must be open too
        return grid.passable(ax, az, bx, az) && grid.passable(ax, az, ax, bz) && grid.passable(bx, az, bx, bz) &&
               grid.passable(ax, bz, bx, bz);
    }
    return true;
}

bool walkableLine(const NavGrid& grid, nu::Vec2 a, nu::Vec2 b) {
    int px = 0;
    int pz = 0;
    if (!grid.cellOf(a, px, pz) || !grid.walkableCell(px, pz)) {
        return false;
    }
    const float length = glm::length(b - a);
    const int samples = std::max(1, static_cast<int>(std::ceil(length / (grid.cellSize * 0.5f))));
    for (int i = 1; i <= samples; ++i) {
        const nu::Vec2 p = a + (b - a) * (static_cast<float>(i) / static_cast<float>(samples));
        int x = 0;
        int z = 0;
        if (!grid.cellOf(p, x, z)) {
            return false;
        }
        if (x == px && z == pz) {
            continue;
        }
        if (!navCanStep(grid, px, pz, x, z)) {
            return false;
        }
        px = x;
        pz = z;
    }
    return true;
}

std::optional<nu::Vec2> nearestWalkable(const NavGrid& grid, nu::Vec2 p, float maxRadius) {
    if (!grid.valid()) {
        return std::nullopt;
    }
    if (grid.isWalkable(p)) {
        return p;
    }
    const int cx = static_cast<int>(std::floor((p.x - grid.origin.x) / grid.cellSize));
    const int cz = static_cast<int>(std::floor((p.y - grid.origin.y) / grid.cellSize));
    const int reach = static_cast<int>(std::ceil(maxRadius / grid.cellSize));
    std::optional<nu::Vec2> best;
    float bestD2 = maxRadius * maxRadius;
    for (int z = cz - reach; z <= cz + reach; ++z) {
        for (int x = cx - reach; x <= cx + reach; ++x) {
            if (!grid.walkableCell(x, z)) {
                continue;
            }
            const nu::Vec2 c = grid.cellCenter(x, z);
            const nu::Vec2 d = c - p;
            const float d2 = glm::dot(d, d);
            if (d2 <= bestD2) {
                bestD2 = d2;
                best = c;
            }
        }
    }
    return best;
}

int navDrop(const NavGrid& grid, int x, int z, int dx, int dz, float maxDrop) {
    const float height = grid.cellHeight(x, z);
    const float step = grid.cellSize * (dx != 0 && dz != 0 ? kSqrt2 : 1.0f);
    for (int k = 1; k <= kDropReach && step * static_cast<float>(k) <= kDropFar; ++k) {
        const int nx = x + dx * k;
        const int nz = z + dz * k;
        const float drop = height - grid.cellHeight(nx, nz);
        if (!grid.openCell(nx, nz) || drop <= kNavMaxStep) {
            return 0; // no edge here, or something in the way
        }
        if (grid.walkableCell(nx, nz)) {
            return drop <= maxDrop ? k : 0;
        }
    }
    return 0;
}

void smoothPath(const NavGrid& grid, nu::Vec2 start, std::vector<nu::Vec2>& points, std::vector<uint8_t>* leaps) {
    if (points.size() < 2) {
        return;
    }
    std::vector<nu::Vec2> out;
    out.reserve(points.size());
    std::vector<uint8_t> outLeaps;
    nu::Vec2 from = start;
    size_t i = 0;
    while (i < points.size()) {
        // Walk forward while the straight line from `from` stays walkable; keep the last one that did.
        size_t j = i;
        while (j + 1 < points.size() && walkableLine(grid, from, points[j + 1])) {
            ++j;
        }
        out.push_back(points[j]);
        if (leaps != nullptr) {
            outLeaps.push_back(j == i ? (*leaps)[i] : uint8_t{0});
        }
        from = points[j];
        i = j + 1;
    }
    points = std::move(out);
    if (leaps != nullptr) {
        *leaps = std::move(outLeaps);
    }
}

NavPath NavPathfinder::find(const NavGrid& grid, nu::Vec2 from, nu::Vec2 to, float maxDrop, int maxExpanded) {
    NavPath result;
    if (!grid.valid()) {
        return result;
    }

    int sx = 0;
    int sz = 0;
    {
        const std::optional<nu::Vec2> start = nearestWalkable(grid, from, 1.5f);
        if (!start || !grid.cellOf(*start, sx, sz)) {
            return result;
        }
    }
    int gx = -1;
    int gz = -1;
    bool goalWalkable = false;
    if (const std::optional<nu::Vec2> goal = nearestWalkable(grid, to, 2.0f)) {
        goalWalkable = grid.cellOf(*goal, gx, gz);
    }
    const bool exactGoal = goalWalkable && grid.isWalkable(to);

    const size_t count = static_cast<size_t>(grid.width) * static_cast<size_t>(grid.depth);
    if (cost_.size() != count) {
        cost_.assign(count, 0.0f);
        parent_.assign(count, -1);
        stamp_.assign(count, 0u);
        closed_.assign(count, uint8_t{0});
        search_ = 0;
    }
    if (++search_ == 0) { // wrapped: forget every stamp
        std::fill(stamp_.begin(), stamp_.end(), 0u);
        search_ = 1;
    }

    const auto index = [&grid](int x, int z) { return static_cast<size_t>(z * grid.width + x); };
    const auto touch = [&](size_t i) {
        if (stamp_[i] != search_) {
            stamp_[i] = search_;
            cost_[i] = std::numeric_limits<float>::infinity();
            parent_[i] = -1;
            closed_[i] = 0;
        }
    };
    // Heuristic toward the goal cell; with no walkable goal, toward the cell `to` falls in.
    int hx = gx;
    int hz = gz;
    if (!goalWalkable) {
        hx = static_cast<int>(std::floor((to.x - grid.origin.x) / grid.cellSize));
        hz = static_cast<int>(std::floor((to.y - grid.origin.y) / grid.cellSize));
    }

    using Entry = std::pair<float, int32_t>; // (f, cell)
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
    const size_t startIndex = index(sx, sz);
    touch(startIndex);
    cost_[startIndex] = 0.0f;
    open.emplace(octile(sx, sz, hx, hz), static_cast<int32_t>(startIndex));

    size_t bestIndex = startIndex;
    float bestH = octile(sx, sz, hx, hz);
    bool reached = false;
    int expanded = 0;
    while (!open.empty() && expanded < maxExpanded) {
        const auto [f, cell] = open.top();
        open.pop();
        const size_t ci = static_cast<size_t>(cell);
        if (closed_[ci] != 0) {
            continue;
        }
        closed_[ci] = 1;
        ++expanded;
        const int x = cell % grid.width;
        const int z = cell / grid.width;
        const float h = octile(x, z, hx, hz);
        if (h < bestH) {
            bestH = h;
            bestIndex = ci;
        }
        if (goalWalkable && x == gx && z == gz) {
            reached = true;
            bestIndex = ci;
            break;
        }
        for (int dz = -1; dz <= 1; ++dz) {
            for (int dx = -1; dx <= 1; ++dx) {
                if (dx == 0 && dz == 0) {
                    continue;
                }
                int nx = x + dx;
                int nz = z + dz;
                float step = (dx != 0 && dz != 0) ? kSqrt2 : 1.0f;
                if (!navCanStep(grid, x, z, nx, nz)) {
                    const int down = maxDrop > 0.0f ? navDrop(grid, x, z, dx, dz, maxDrop) : 0;
                    if (down == 0) {
                        continue;
                    }
                    nx = x + dx * down;
                    nz = z + dz * down;
                    step = step * static_cast<float>(down) + kDropCost;
                }
                const size_t ni = index(nx, nz);
                touch(ni);
                if (closed_[ni] != 0) {
                    continue;
                }
                const float g = cost_[ci] + step;
                if (g < cost_[ni]) {
                    cost_[ni] = g;
                    parent_[ni] = cell;
                    open.emplace(g + octile(nx, nz, hx, hz), static_cast<int32_t>(ni));
                }
            }
        }
    }

    for (int32_t at = static_cast<int32_t>(bestIndex); at >= 0 && static_cast<size_t>(at) != startIndex;
         at = parent_[static_cast<size_t>(at)]) {
        const int32_t before = parent_[static_cast<size_t>(at)];
        const int x = at % grid.width;
        const int z = at / grid.width;
        result.points.push_back(grid.cellCenter(x, z));
        result.leaps.push_back(navCanStep(grid, before % grid.width, before / grid.width, x, z) ? 0 : 1);
    }
    std::reverse(result.points.begin(), result.points.end());
    std::reverse(result.leaps.begin(), result.leaps.end());
    result.reached = reached;
    if (reached && exactGoal) {
        if (result.points.empty()) {
            result.points.push_back(to);
            result.leaps.push_back(0);
        } else {
            result.points.back() = to;
        }
    }
    smoothPath(grid, from, result.points, &result.leaps);
    return result;
}

// ---- Spit arc ------------------------------------------------------------------------------------

nu::Vec3 ShotArc::at(float t) const {
    return start + velocity * t - nu::Vec3{0.0f, 0.5f * gravity * t * t, 0.0f};
}

ShotArc launchArc(const nu::Vec3& start, const nu::Vec3& target, float speed, float gravity) {
    const nu::Vec3 delta = target - start;
    const float horiz = std::sqrt(delta.x * delta.x + delta.z * delta.z);
    float t = std::max(0.25f, horiz / std::max(1.0f, speed * 0.9f));
    t = std::min(t, 1.25f);
    ShotArc arc;
    arc.start = start;
    arc.velocity = {delta.x / t, (delta.y + 0.5f * gravity * t * t) / t, delta.z / t};
    arc.gravity = gravity;
    arc.time = t;
    return arc;
}

ShotArc leapArc(const nu::Vec3& from, const nu::Vec3& to, float hop, float gravity) {
    const float down = std::max(0.0f, from.y - to.y);
    ShotArc arc;
    arc.time = (hop + std::sqrt(hop * hop + 2.0f * gravity * down)) / gravity;
    arc.start = from;
    arc.velocity = {(to.x - from.x) / arc.time, hop, (to.z - from.z) / arc.time};
    arc.gravity = gravity;
    return arc;
}

bool arcBlocked(const ShotArc& arc, int segments, float endFraction,
                const std::function<bool(const nu::Vec3&, const nu::Vec3&)>& blocked) {
    const int n = std::max(1, segments);
    const float end = arc.time * std::clamp(endFraction, 0.0f, 1.0f);
    nu::Vec3 a = arc.start;
    for (int i = 1; i <= n; ++i) {
        const nu::Vec3 b = arc.at(end * static_cast<float>(i) / static_cast<float>(n));
        if (blocked(a, b)) {
            return true;
        }
        a = b;
    }
    return false;
}

} // namespace nine
