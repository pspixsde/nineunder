#include "terrain.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace nine {
namespace {

[[nodiscard]] bool isSloped(MapObjectKind kind) {
    return kind == MapObjectKind::Ramp || kind == MapObjectKind::Stairs;
}

} // namespace

// Yaw follows glm::rotate about +Y (procgen::yawQuat): local +X maps to (cos a, 0, -sin a).
nu::Vec2 TerrainPiece::toWorld(nu::Vec2 local) const {
    const float c = std::cos(yaw);
    const float s = std::sin(yaw);
    return center + nu::Vec2{local.x * c + local.y * s, -local.x * s + local.y * c};
}

nu::Vec2 TerrainPiece::toLocal(nu::Vec2 world) const {
    const nu::Vec2 d = world - center;
    const float c = std::cos(yaw);
    const float s = std::sin(yaw);
    return {d.x * c - d.y * s, d.x * s + d.y * c};
}

bool TerrainPiece::contains(nu::Vec2 world, float margin) const {
    const nu::Vec2 l = toLocal(world);
    return std::abs(l.x) <= size.x * 0.5f + margin && std::abs(l.y) <= size.z * 0.5f + margin;
}

int TerrainPiece::stepCount() const {
    return std::max(2, static_cast<int>(std::lround(size.y / kStairRiser)));
}

float TerrainPiece::riser() const {
    return size.y / static_cast<float>(stepCount());
}

float TerrainPiece::lowTop() const {
    switch (kind) {
    case MapObjectKind::Ramp:
        return base;
    case MapObjectKind::Stairs:
        // The collider runs along the step nosings, half a riser above the step fronts.
        return base + riser() * 0.5f;
    case MapObjectKind::Basin:
        return base - size.y;
    default:
        return base + size.y;
    }
}

float TerrainPiece::highTop() const {
    if (isSloped(kind)) {
        return lowTop() + size.y;
    }
    return lowTop();
}

float TerrainPiece::topAt(nu::Vec2 world) const {
    if (!isSloped(kind)) {
        return lowTop();
    }
    const float along = std::clamp(toLocal(world).y / std::max(size.z, 0.01f) + 0.5f, 0.0f, 1.0f);
    return lowTop() + size.y * along;
}

std::optional<TerrainBox> TerrainPiece::collider() const {
    const nu::Quat yawQ = glm::angleAxis(yaw, nu::Vec3{0.0f, 1.0f, 0.0f});
    if (kind == MapObjectKind::Terrace) {
        // Sunk half a metre so no gap opens where it meets lower or uneven ground.
        constexpr float kSink = 0.5f;
        const float h = size.y + kSink;
        return TerrainBox{{center.x, base + size.y - h * 0.5f, center.y}, {size.x * 0.5f, h * 0.5f, size.z * 0.5f}, yawQ};
    }
    if (!isSloped(kind)) {
        return std::nullopt;
    }
    // A box pitched so its top face is the walking plane from lowTop() to highTop().
    const float run = std::max(size.z, 0.01f);
    const float angle = std::atan2(size.y, run);
    const float slopeLength = std::sqrt(run * run + size.y * size.y);
    const nu::Quat pitch = glm::angleAxis(-angle, nu::Vec3{1.0f, 0.0f, 0.0f}); // +Z end up
    const nu::Vec3 up = pitch * nu::Vec3{0.0f, 1.0f, 0.0f};
    const nu::Vec3 topCenter{0.0f, (lowTop() + highTop()) * 0.5f, 0.0f};
    const nu::Vec3 local = topCenter - up * (kRampColliderThickness * 0.5f);
    const nu::Vec3 offset = yawQ * nu::Vec3{local.x, 0.0f, local.z};
    return TerrainBox{{center.x + offset.x, local.y, center.y + offset.z},
                      {size.x * 0.5f, kRampColliderThickness * 0.5f, slopeLength * 0.5f},
                      yawQ * pitch};
}

TerrainPiece terrainPieceFrom(const MapObject& obj) {
    TerrainPiece p;
    p.kind = obj.kind;
    p.center = {obj.position.x, obj.position.z};
    p.base = obj.position.y;
    p.size = {std::max(0.5f, obj.size.x), std::max(0.05f, obj.size.y), std::max(0.5f, obj.size.z)};
    p.yaw = glm::radians(obj.yaw);
    p.variant = obj.variant;
    return p;
}

// ---- Terrain -----------------------------------------------------------------------------------

void Terrain::build(const ArenaMap& map, std::shared_ptr<const GroundField> ground) {
    ground_ = std::move(ground);
    pieces_.clear();
    for (const MapObject& obj : map.objects) {
        if (isTerrainKind(obj.kind)) {
            pieces_.push_back(terrainPieceFrom(obj));
        }
    }
}

float Terrain::groundHeight(nu::Vec2 p) const {
    const float floor = ground_ ? ground_->sample(ground_->height, p) : 0.0f;
    float h = floor;
    for (const TerrainPiece& piece : pieces_) {
        if (piece.kind != MapObjectKind::Basin || !piece.contains(p)) {
            continue;
        }
        // Distance in from the rim (the nearer side of the rectangle).
        const nu::Vec2 l = piece.toLocal(p);
        const float inside = std::min(piece.size.x * 0.5f - std::abs(l.x), piece.size.z * 0.5f - std::abs(l.y));
        h = std::min(h, floor - piece.size.y * std::clamp(inside / kBasinRimBand, 0.0f, 1.0f));
    }
    return h;
}

float Terrain::surfaceHeight(nu::Vec2 p) const {
    float h = groundHeight(p);
    for (const TerrainPiece& piece : pieces_) {
        if (piece.kind != MapObjectKind::Basin && piece.contains(p)) {
            h = std::max(h, piece.topAt(p));
        }
    }
    return h;
}

bool Terrain::nearBasinRim(nu::Vec2 p, float margin) const {
    for (const TerrainPiece& piece : pieces_) {
        if (piece.kind != MapObjectKind::Basin || !piece.contains(p, margin)) {
            continue;
        }
        const nu::Vec2 l = piece.toLocal(p);
        const float inside = std::min(piece.size.x * 0.5f - std::abs(l.x), piece.size.z * 0.5f - std::abs(l.y));
        if (inside < kBasinRimBand + margin) {
            return true;
        }
    }
    return false;
}

bool Terrain::underPiece(nu::Vec2 p, float margin) const {
    return std::any_of(pieces_.begin(), pieces_.end(), [&](const TerrainPiece& piece) {
        return piece.kind != MapObjectKind::Basin && piece.contains(p, margin);
    });
}

std::optional<nu::Vec3> Terrain::raycast(const nu::Vec3& origin, const nu::Vec3& dir, float maxDistance) const {
    const float len = glm::length(dir);
    if (len < 1.0e-6f || maxDistance <= 0.0f) {
        return std::nullopt;
    }
    const nu::Vec3 d = dir / len;
    const auto below = [&](float t) {
        const nu::Vec3 p = origin + d * t;
        return p.y <= surfaceHeight(nu::Vec2{p.x, p.z});
    };
    if (below(0.0f)) {
        return std::nullopt; // starts under the surface
    }
    constexpr float kStep = 0.2f;
    float prev = 0.0f;
    for (float t = kStep; prev < maxDistance; t += kStep) {
        t = std::min(t, maxDistance);
        if (below(t)) {
            float lo = prev;
            float hi = t;
            for (int i = 0; i < 16; ++i) {
                const float mid = (lo + hi) * 0.5f;
                (below(mid) ? hi : lo) = mid;
            }
            return origin + d * hi;
        }
        prev = t;
    }
    return std::nullopt;
}

void Terrain::appendColliders(std::vector<TerrainBox>& out) const {
    for (const TerrainPiece& piece : pieces_) {
        if (const auto box = piece.collider()) {
            out.push_back(*box);
        }
    }
}

// ---- Navigation grid ---------------------------------------------------------------------------

bool NavGrid::cellOf(nu::Vec2 p, int& x, int& z) const {
    if (!valid()) {
        return false;
    }
    x = static_cast<int>(std::floor((p.x - origin.x) / cellSize));
    z = static_cast<int>(std::floor((p.y - origin.y) / cellSize));
    return x >= 0 && z >= 0 && x < width && z < depth;
}

nu::Vec2 NavGrid::cellCenter(int x, int z) const {
    return origin + nu::Vec2{(static_cast<float>(x) + 0.5f) * cellSize, (static_cast<float>(z) + 0.5f) * cellSize};
}

bool NavGrid::walkableCell(int x, int z) const {
    return x >= 0 && z >= 0 && x < width && z < depth && walkable[static_cast<size_t>(z * width + x)] != 0;
}

float NavGrid::cellHeight(int x, int z) const {
    if (x < 0 || z < 0 || x >= width || z >= depth) {
        return 0.0f;
    }
    return heights[static_cast<size_t>(z * width + x)];
}

bool NavGrid::openCell(int x, int z) const {
    return x >= 0 && z >= 0 && x < width && z < depth && open[static_cast<size_t>(z * width + x)] != 0;
}

bool NavGrid::isWalkable(nu::Vec2 p) const {
    int x = 0;
    int z = 0;
    return cellOf(p, x, z) && walkableCell(x, z);
}

bool NavGrid::passable(int ax, int az, int bx, int bz) const {
    if (std::abs(ax - bx) > 1 || std::abs(az - bz) > 1 || !walkableCell(ax, az) || !walkableCell(bx, bz)) {
        return false;
    }
    return std::abs(cellHeight(ax, az) - cellHeight(bx, bz)) <= kNavMaxStep;
}

int NavGrid::walkableCount() const {
    return static_cast<int>(std::count(walkable.begin(), walkable.end(), uint8_t{1}));
}

NavGrid bakeNavGrid(const Terrain& terrain, const std::vector<NavObstacle>& obstacles, nu::Vec2 boundsMin,
                    nu::Vec2 boundsMax, const std::function<bool(nu::Vec2)>& inArena, float cellSize) {
    NavGrid grid;
    grid.cellSize = std::max(0.1f, cellSize);
    grid.origin = boundsMin;
    grid.width = std::max(0, static_cast<int>(std::ceil((boundsMax.x - boundsMin.x) / grid.cellSize)));
    grid.depth = std::max(0, static_cast<int>(std::ceil((boundsMax.y - boundsMin.y) / grid.cellSize)));
    const size_t count = static_cast<size_t>(grid.width) * static_cast<size_t>(grid.depth);
    grid.heights.assign(count, 0.0f);
    grid.walkable.assign(count, uint8_t{0});
    grid.open.assign(count, uint8_t{0});
    updateNavGrid(grid, terrain, obstacles, boundsMin, boundsMax, inArena);
    return grid;
}

void updateNavGrid(NavGrid& grid, const Terrain& terrain, const std::vector<NavObstacle>& obstacles, nu::Vec2 lo,
                   nu::Vec2 hi, const std::function<bool(nu::Vec2)>& inArena) {
    const auto cell = [&grid](float at, float origin, int cells) {
        return std::clamp(static_cast<int>(std::floor((at - origin) / grid.cellSize)), 0, std::max(0, cells - 1));
    };
    if (!grid.valid()) {
        return;
    }
    const int x0 = cell(lo.x, grid.origin.x, grid.width);
    const int x1 = cell(hi.x, grid.origin.x, grid.width);
    const int z0 = cell(lo.y, grid.origin.y, grid.depth);
    const int z1 = cell(hi.y, grid.origin.y, grid.depth);

    // Points around a cell centre at the agent's radius: a wall rising above any of them is too close.
    constexpr int kRing = 8;
    nu::Vec2 ring[kRing];
    for (int i = 0; i < kRing; ++i) {
        const float a = 6.2831853f * static_cast<float>(i) / static_cast<float>(kRing);
        ring[i] = nu::Vec2{std::cos(a), std::sin(a)} * kNavAgentRadius;
    }

    for (int z = z0; z <= z1; ++z) {
        for (int x = x0; x <= x1; ++x) {
            const nu::Vec2 c = grid.cellCenter(x, z);
            const size_t i = static_cast<size_t>(z * grid.width + x);
            const float h = terrain.surfaceHeight(c);
            grid.heights[i] = h;
            grid.walkable[i] = 0;
            grid.open[i] = 0;
            if (inArena && !inArena(c)) {
                continue;
            }
            bool ok = true;
            for (const nu::Vec2& r : ring) {
                if (terrain.surfaceHeight(c + r) > h + kNavMaxStep) {
                    ok = false; // at the foot of a wall
                    break;
                }
            }
            bool open = true;
            for (size_t o = 0; (ok || open) && o < obstacles.size(); ++o) {
                const NavObstacle& ob = obstacles[o];
                if (ob.top < h + 0.1f) {
                    continue; // below the feet
                }
                const nu::Vec2 d = c - ob.center;
                const float cs = std::cos(ob.yaw);
                const float sn = std::sin(ob.yaw);
                const nu::Vec2 l{d.x * cs - d.y * sn, d.x * sn + d.y * cs};
                const nu::Vec2 out{std::max(0.0f, std::abs(l.x) - ob.halfExtents.x),
                                   std::max(0.0f, std::abs(l.y) - ob.halfExtents.y)};
                if (glm::dot(out, out) < kNavAgentRadius * kNavAgentRadius) {
                    open = false;
                    ok = ok && ob.bottom > h + 2.0f; // overhead
                }
            }
            grid.walkable[i] = ok ? 1 : 0;
            grid.open[i] = open ? 1 : 0;
        }
    }
}

} // namespace nine
