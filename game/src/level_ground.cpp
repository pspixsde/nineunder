#include "level_ground.hpp"

#include "nu/core/log.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <functional>
#include <unordered_map>

namespace nine {
namespace {

constexpr float kMargin = 14.0f; ///< Grid beyond the outermost shapes.
constexpr float kMeld = 3.0f;    ///< Rooms and paths run into each other over this many metres.
constexpr float kEase = 2.5f;    ///< A room's floor meets a path of another height over this many metres.

[[nodiscard]] float smooth(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

[[nodiscard]] float hash(int x, int z) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(z) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xffffu) / 65535.0f;
}

/// Smooth value noise, 0..1.
[[nodiscard]] float noise(nu::Vec2 p) {
    const float fx = std::floor(p.x);
    const float fz = std::floor(p.y);
    const int x = static_cast<int>(fx);
    const int z = static_cast<int>(fz);
    const float u = smooth(0.0f, 1.0f, p.x - fx);
    const float v = smooth(0.0f, 1.0f, p.y - fz);
    return glm::mix(glm::mix(hash(x, z), hash(x + 1, z), u), glm::mix(hash(x, z + 1), hash(x + 1, z + 1), u), v);
}

[[nodiscard]] float distanceToSegment(nu::Vec2 p, nu::Vec2 a, nu::Vec2 b) {
    const nu::Vec2 ab = b - a;
    const float len2 = glm::dot(ab, ab);
    const float t = len2 > 1.0e-9f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
    return glm::length(p - (a + ab * t));
}

[[nodiscard]] float smoothMax(float a, float b, float k) {
    const float h = std::max(k - std::abs(a - b), 0.0f) / k;
    return std::max(a, b) + h * h * k * 0.25f;
}

[[nodiscard]] nu::Vec2 flat(const nu::Vec3& p) {
    return {p.x, p.z};
}

/// How far along a path (0..1) `p` is.
[[nodiscard]] float pathAlong(const GroundShape& s, nu::Vec2 p) {
    const nu::Vec2 ab = flat(s.to) - flat(s.position);
    return std::clamp(glm::dot(p - flat(s.position), ab) / std::max(glm::dot(ab, ab), 1.0e-6f), 0.0f, 1.0f);
}

/// Signed distance to a shape's edge, positive inside.
[[nodiscard]] float inside(const GroundShape& s, nu::Vec2 p) {
    if (s.kind == GroundKind::Path) {
        return s.size.x * 0.5f - distanceToSegment(p, flat(s.position), flat(s.to));
    }
    nu::Vec2 half{s.size.x * 0.5f, s.size.z * 0.5f};
    nu::Vec2 center = flat(s.position);
    float yaw = glm::radians(s.yaw);
    if (s.kind == GroundKind::Bridge) {
        const nu::Vec2 ab = flat(s.to) - center;
        half.y = glm::length(ab) * 0.5f;
        center += ab * 0.5f;
        yaw = std::atan2(ab.x, ab.y);
    }
    const nu::Vec2 d = p - center;
    const float c = std::cos(yaw);
    const float sn = std::sin(yaw);
    const nu::Vec2 l{std::abs(d.x * c - d.y * sn), std::abs(d.x * sn + d.y * c)};
    const float r = std::min(s.round, std::min(half.x, half.y));
    const nu::Vec2 q = l - half + nu::Vec2{r};
    return r - glm::length(glm::max(q, nu::Vec2{0.0f})) - std::min(std::max(q.x, q.y), 0.0f);
}

[[nodiscard]] float floorOf(const GroundShape& s, nu::Vec2 p) {
    return s.kind == GroundKind::Room ? s.position.y : glm::mix(s.position.y, s.to.y, pathAlong(s, p));
}

[[nodiscard]] bool isGround(const GroundShape& s) {
    return s.kind != GroundKind::Side && s.kind != GroundKind::Sink;
}

struct Contour {
    std::vector<GroundEdge> edges;     ///< As cut out of the grid.
    std::vector<GroundEdge> simple;    ///< The same line with fewer points.
};

/// The line where `f` crosses zero (positive inside).
[[nodiscard]] Contour contourOf(const std::vector<float>& f, const GroundField& g) {
    Contour out;
    const auto id = [&](int x, int z) { return static_cast<size_t>(z * g.nx + x); };
    const auto node = [&](int x, int z) { return g.origin + nu::Vec2{static_cast<float>(x), static_cast<float>(z)} * GroundField::kCell; };
    std::unordered_map<size_t, std::vector<std::pair<size_t, size_t>>> at; // crossing -> (other crossing, edge)
    std::unordered_map<size_t, nu::Vec2> where;
    std::vector<std::pair<size_t, size_t>> ends;
    for (int z = 0; z + 1 < g.nz; ++z) {
        for (int x = 0; x + 1 < g.nx; ++x) {
            const float v[4] = {f[id(x, z)], f[id(x + 1, z)], f[id(x + 1, z + 1)], f[id(x, z + 1)]};
            int mask = 0;
            for (int k = 0; k < 4; ++k) {
                mask |= (v[k] > 0.0f ? 1 : 0) << k;
            }
            if (mask == 0 || mask == 15) {
                continue;
            }
            const nu::Vec2 c[4] = {node(x, z), node(x + 1, z), node(x + 1, z + 1), node(x, z + 1)};
            const size_t side[4] = {id(x, z) * 2, id(x + 1, z) * 2 + 1, id(x, z + 1) * 2, id(x, z) * 2 + 1}; // top, right, bottom, left
            size_t cross[4];
            int crossings = 0;
            for (int k = 0; k < 4; ++k) {
                const int n = (k + 1) % 4;
                if ((v[k] > 0.0f) != (v[n] > 0.0f)) {
                    where[side[k]] = glm::mix(c[k], c[n], std::clamp(v[k] / (v[k] - v[n]), 0.02f, 0.98f));
                    cross[crossings++] = side[k];
                }
            }
            const nu::Vec2 uphill{v[1] + v[2] - v[0] - v[3], v[2] + v[3] - v[0] - v[1]};
            const auto add = [&](size_t i, size_t j) {
                GroundEdge e{where[i], where[j], {}};
                const nu::Vec2 d = e.b - e.a;
                const float len = glm::length(d);
                e.out = len > 1.0e-6f ? nu::Vec2{d.y, -d.x} / len : nu::Vec2{0.0f, 1.0f};
                if (glm::dot(e.out, uphill) > 0.0f) {
                    e.out = -e.out;
                }
                at[i].push_back({j, out.edges.size()});
                at[j].push_back({i, out.edges.size()});
                ends.push_back({i, j});
                out.edges.push_back(e);
            };
            if (crossings == 2) {
                add(cross[0], cross[1]);
            } else { // a saddle: which corners hang together depends on the middle
                const bool middle = v[0] + v[1] + v[2] + v[3] > 0.0f;
                const bool cutFirst = (v[0] > 0.0f) != middle; // corner 0 stands alone
                add(cross[0], cutFirst ? cross[3] : cross[1]);
                add(cutFirst ? cross[1] : cross[3], cross[2]);
            }
        }
    }

    // Walk the loops, and leave out points that lie on the line between their neighbours.
    std::vector<uint8_t> done(out.edges.size(), 0);
    for (size_t first = 0; first < out.edges.size(); ++first) {
        if (done[first] != 0) {
            continue;
        }
        std::vector<nu::Vec2> loop{where[ends[first].first]};
        std::vector<nu::Vec2> outs;
        size_t edge = first;
        size_t to = ends[first].second;
        while (done[edge] == 0) {
            done[edge] = 1;
            loop.push_back(where[to]);
            outs.push_back(out.edges[edge].out);
            bool found = false;
            for (const auto& [next, e] : at[to]) {
                if (done[e] == 0) {
                    edge = e;
                    to = next;
                    found = true;
                    break;
                }
            }
            if (!found) {
                break;
            }
        }
        const std::function<void(size_t, size_t)> split = [&](size_t a, size_t b) {
            size_t far = a;
            float worst = 0.07f;
            for (size_t k = a + 1; k < b; ++k) {
                if (const float d = distanceToSegment(loop[k], loop[a], loop[b]); d > worst) {
                    worst = d;
                    far = k;
                }
            }
            if (far != a) {
                split(a, far);
                split(far, b);
                return;
            }
            GroundEdge e{loop[a], loop[b], {}};
            const nu::Vec2 d = e.b - e.a;
            if (glm::length(d) < 1.0e-4f) {
                return;
            }
            e.out = glm::normalize(nu::Vec2{d.y, -d.x});
            if (glm::dot(e.out, outs[a]) < 0.0f) {
                e.out = -e.out;
            }
            out.simple.push_back(e);
        };
        const size_t middle = (loop.size() - 1) / 2;
        if (middle > 0) {
            split(0, middle);
            split(middle, loop.size() - 1);
        }
    }
    return out;
}

/// Exact distances to the contour, handed on from node to node.
[[nodiscard]] std::vector<float> distancesTo(const std::vector<GroundEdge>& edges, const std::vector<float>& f, const GroundField& g) {
    std::vector<int> nearest(f.size(), -1);
    std::vector<float> dist(f.size(), 1.0e6f);
    const auto node = [&](int x, int z) { return g.origin + nu::Vec2{static_cast<float>(x), static_cast<float>(z)} * GroundField::kCell; };
    const auto offer = [&](int x, int z, int edge) {
        if (edge < 0 || x < 0 || z < 0 || x >= g.nx || z >= g.nz) {
            return;
        }
        const size_t i = static_cast<size_t>(z * g.nx + x);
        const GroundEdge& e = edges[static_cast<size_t>(edge)];
        if (const float d = distanceToSegment(node(x, z), e.a, e.b); d < dist[i]) {
            dist[i] = d;
            nearest[i] = edge;
        }
    };
    for (size_t k = 0; k < edges.size(); ++k) {
        const nu::Vec2 mid = ((edges[k].a + edges[k].b) * 0.5f - g.origin) / GroundField::kCell;
        const int x = static_cast<int>(std::floor(mid.x));
        const int z = static_cast<int>(std::floor(mid.y));
        for (int c = 0; c < 4; ++c) {
            offer(x + (c & 1), z + (c >> 1), static_cast<int>(k));
        }
    }
    const auto from = [&](int x, int z) {
        return x < 0 || z < 0 || x >= g.nx || z >= g.nz ? -1 : nearest[static_cast<size_t>(z * g.nx + x)];
    };
    for (int round = 0; round < 2; ++round) {
        for (int z = 0; z < g.nz; ++z) {
            for (int x = 0; x < g.nx; ++x) {
                for (const int dx : {-1, 0, 1}) {
                    offer(x, z, from(x + dx, z - 1));
                }
                offer(x, z, from(x - 1, z));
            }
            for (int x = g.nx - 1; x >= 0; --x) {
                offer(x, z, from(x + 1, z));
            }
        }
        for (int z = g.nz - 1; z >= 0; --z) {
            for (int x = g.nx - 1; x >= 0; --x) {
                for (const int dx : {-1, 0, 1}) {
                    offer(x, z, from(x + dx, z + 1));
                }
                offer(x, z, from(x + 1, z));
            }
            for (int x = 0; x < g.nx; ++x) {
                offer(x, z, from(x - 1, z));
            }
        }
    }
    for (size_t i = 0; i < dist.size(); ++i) {
        dist[i] = f[i] > 0.0f ? dist[i] : -dist[i];
    }
    return dist;
}

} // namespace

nu::Vec2 toDen(nu::Vec2 p) {
    const nu::Vec2 d = p - kDenMouth;
    return {d.x * kDenFacing.y - d.y * kDenFacing.x, glm::dot(d, kDenFacing)};
}

bool inDen(nu::Vec2 p, float margin) {
    const nu::Vec2 q = toDen(p);
    return std::abs(q.x) < kDenFrontHalf + 4.0f * kDenScale + margin && q.y < 0.5f * kDenScale + margin && q.y > -kDenDepth - margin;
}

float GroundField::sample(const std::vector<float>& grid, nu::Vec2 p) const {
    const nu::Vec2 q = (p - origin) / kCell;
    const float fx = std::clamp(q.x, 0.0f, static_cast<float>(nx - 1) - 1.0e-3f);
    const float fz = std::clamp(q.y, 0.0f, static_cast<float>(nz - 1) - 1.0e-3f);
    const int x = static_cast<int>(fx);
    const int z = static_cast<int>(fz);
    const float u = fx - static_cast<float>(x);
    const float v = fz - static_cast<float>(z);
    const float* a = &grid[static_cast<size_t>(z * nx + x)];
    const float* b = a + nx;
    return (a[0] * (1.0f - u) + a[1] * u) * (1.0f - v) + (b[0] * (1.0f - u) + b[1] * u) * v;
}

float GroundField::distance(const std::vector<float>& grid, nu::Vec2 p) const {
    const nu::Vec2 hi = origin + nu::Vec2{static_cast<float>(nx - 1), static_cast<float>(nz - 1)} * kCell;
    return sample(grid, p) - glm::length(p - glm::clamp(p, origin, hi));
}

std::vector<GroundShape> defaultGround() {
    GroundShape court;
    court.size = {97.0f, 0.0f, 59.0f};
    court.position = {0.0f, 0.0f, -3.0f};
    court.round = 24.0f;
    court.side = 1.6f;
    return {court};
}

std::shared_ptr<const GroundField> buildGroundField(std::span<const GroundShape> shapes, bool arenaOne) {
    auto field = std::make_shared<GroundField>();
    GroundField& g = *field;
    nu::Vec2 lo{1.0e9f};
    nu::Vec2 hi{-1.0e9f};
    for (const GroundShape& s : shapes) {
        if (!isGround(s)) {
            continue;
        }
        const float reach = s.kind == GroundKind::Room ? glm::length(nu::Vec2{s.size.x, s.size.z}) * 0.5f : s.size.x * 0.5f;
        for (const nu::Vec3& at : {s.position, s.kind == GroundKind::Room ? s.position : s.to}) {
            nu::Vec2 r{reach};
            if (s.kind == GroundKind::Room && s.yaw == 0.0f) {
                r = nu::Vec2{s.size.x, s.size.z} * 0.5f;
            }
            lo = glm::min(lo, flat(at) - r);
            hi = glm::max(hi, flat(at) + r);
        }
    }
    g.origin = glm::floor(lo - nu::Vec2{kMargin});
    g.nx = static_cast<int>(std::ceil((hi.x + kMargin - g.origin.x) / GroundField::kCell)) + 1;
    g.nz = static_cast<int>(std::ceil((hi.y + kMargin - g.origin.y) / GroundField::kCell)) + 1;
    const size_t count = static_cast<size_t>(g.nx) * static_cast<size_t>(g.nz);
    g.height.resize(count);
    g.side.resize(count);
    g.paved.resize(count);
    std::vector<float> walk(count);
    std::vector<float> land(count);

    for (int z = 0; z < g.nz; ++z) {
        for (int x = 0; x < g.nx; ++x) {
            const nu::Vec2 p = g.origin + nu::Vec2{static_cast<float>(x), static_cast<float>(z)} * GroundField::kCell;
            float solid = -1.0e6f;
            float bridge = -1.0e6f;
            float room = 0.0f;
            for (const GroundShape& s : shapes) {
                if (s.kind == GroundKind::Room) {
                    room = std::max(room, smooth(-kEase, 0.0f, inside(s, p)));
                }
            }
            float sum = 0.0f;
            float height = 0.0f;
            float side = 0.0f;
            float paved = 0.0f;
            const float broad = noise(p * 0.11f) - 0.5f;
            const float fine = noise(p * 0.37f + nu::Vec2{31.0f, 7.0f}) - 0.5f;
            for (const GroundShape& s : shapes) {
                if (!isGround(s)) {
                    continue;
                }
                const float d = inside(s, p);
                if (s.kind == GroundKind::Bridge) {
                    bridge = std::max(bridge, d);
                } else {
                    solid = smoothMax(solid, d + s.rough * (2.2f * broad + 1.0f * fine), kMeld);
                }
                const float off = std::max(0.0f, -d);
                const float near = smooth(-kEase, 0.0f, d) * (s.kind == GroundKind::Room ? 1.0f : 1.0f - room);
                const float w = near + 1.0e-3f / (1.0f + off * off * off * off * 0.01f);
                sum += w;
                height += w * floorOf(s, p);
                side += w * (s.kind == GroundKind::Bridge ? -std::abs(s.side) : s.side); // a bridge has a drop under it, never a crag
                paved += w * s.paved;
            }
            height /= sum;
            side /= sum;
            paved /= sum;
            for (const GroundShape& s : shapes) {
                if (s.kind == GroundKind::Side) {
                    side = glm::mix(side, s.side, smooth(-5.0f, 1.0f, inside(s, p)));
                } else if (s.kind == GroundKind::Sink) {
                    g.sink.resize(count, -1.0e3f);
                    g.sinkInk = s.position.y;
                    float& in = g.sink[static_cast<size_t>(z * g.nx + x)];
                    in = std::max(in, inside(s, p) + s.rough * (2.2f * broad + 1.0f * fine));
                }
            }
            if (arenaOne) {
                const float wall = p.y - kIslandWallZ * kArenaScaleV2;
                const nu::Vec2 den = toDen(p);
                solid = std::min({solid, wall, den.y + 0.9f * std::max(0.0f, std::abs(den.x) - kDenFrontHalf)});
            }
            const size_t i = static_cast<size_t>(z * g.nx + x);
            // Bare earth is never quite level.
            g.height[i] = height + (1.0f - std::clamp(paved, 0.0f, 1.0f)) * 0.34f * (noise(p * 0.17f + nu::Vec2{5.0f, 90.0f}) - 0.5f);
            g.side[i] = side;
            g.paved[i] = paved;
            land[i] = solid;
            walk[i] = std::max(solid, bridge);
        }
    }
    const Contour landLine = contourOf(land, g);
    const Contour walkLine = contourOf(walk, g);
    g.land = distancesTo(landLine.edges, land, g);
    g.walk = distancesTo(walkLine.edges, walk, g);
    g.landEdge = landLine.simple;
    g.walkEdge = walkLine.simple;
    NU_LOG_INFO("Level ground: {} shapes, {} x {} nodes, {} stretches of edge", shapes.size(), g.nx, g.nz, g.walkEdge.size());
    return field;
}

std::shared_ptr<const GroundField> loadGroundField(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    char magic[4]{};
    int32_t size[2]{};
    float origin[2]{};
    in.read(magic, sizeof(magic));
    in.read(reinterpret_cast<char*>(size), sizeof(size));
    in.read(reinterpret_cast<char*>(origin), sizeof(origin));
    if (!in || std::memcmp(magic, "NUGF", 4) != 0 || size[0] < 2 || size[1] < 2 || size[0] > 8192 || size[1] > 8192) {
        NU_LOG_ERROR("No ground in {}", path.string());
        return nullptr;
    }
    auto field = std::make_shared<GroundField>();
    GroundField& g = *field;
    g.origin = {origin[0], origin[1]};
    g.nx = size[0];
    g.nz = size[1];
    const size_t count = static_cast<size_t>(g.nx) * static_cast<size_t>(g.nz);
    g.height.resize(count);
    std::vector<float> walk(count);
    in.read(reinterpret_cast<char*>(g.height.data()), static_cast<std::streamsize>(count * sizeof(float)));
    in.read(reinterpret_cast<char*>(walk.data()), static_cast<std::streamsize>(count * sizeof(float)));
    if (!in) {
        NU_LOG_ERROR("{} ends too soon", path.string());
        return nullptr;
    }
    g.dry = true;
    g.side.assign(count, 2.0f);
    g.paved.assign(count, 0.0f);
    const Contour line = contourOf(walk, g);
    g.walk = distancesTo(line.edges, walk, g);
    g.land = g.walk;
    g.walkEdge = line.simple;
    g.landEdge = line.simple;
    return field;
}

// ---- IslandShape -------------------------------------------------------------------------------

bool GroundBar::covers(nu::Vec2 p, float margin) const {
    const nu::Vec2 d = p - center;
    const float c = std::cos(yaw);
    const float s = std::sin(yaw);
    return std::abs(d.x * c - d.y * s) < half.x + margin && std::abs(d.x * s + d.y * c) < half.y + margin;
}

bool IslandShape::walkable(nu::Vec2 p, float margin, bool includePath) const {
    if (includePath && p.x >= pathMin.x + margin && p.x <= pathMax.x - margin && p.y >= pathMin.y + margin && p.y <= wallZ + 2.0f / unit) {
        return true;
    }
    if (!field || edgeDistance(p) < std::max(margin, 1.0e-4f)) {
        return false;
    }
    return std::none_of(bars.begin(), bars.end(), [&](const GroundBar& b) { return b.shut && b.covers(p * unit, margin * unit); });
}

nu::Vec3 IslandShape::clampInside(const nu::Vec3& p, float margin) const {
    nu::Vec2 q{p.x, p.z};
    if (!field || walkable(q, margin, false)) {
        return p;
    }
    constexpr float kStep = 0.25f;
    for (int i = 0; i < 12; ++i) { // up the distance field
        const float d = edgeDistance(q);
        if (d >= margin) {
            break;
        }
        const float e = kStep / unit;
        const nu::Vec2 up{edgeDistance(q + nu::Vec2{e, 0.0f}) - edgeDistance(q - nu::Vec2{e, 0.0f}),
                          edgeDistance(q + nu::Vec2{0.0f, e}) - edgeDistance(q - nu::Vec2{0.0f, e})};
        const float len = glm::length(up);
        if (len < 1.0e-5f) {
            break;
        }
        q += up / len * (margin - d + 0.004f / unit);
    }
    for (const GroundBar& b : bars) { // out of a closed bridge, by the shorter way
        if (b.shut && b.covers(q * unit, margin * unit)) {
            const nu::Vec2 along{std::sin(b.yaw), std::cos(b.yaw)};
            const float at = glm::dot(q * unit - b.center, along);
            q += along * ((at < 0.0f ? -1.0f : 1.0f) * (b.half.y + margin * unit + 0.02f) - at) / unit;
        }
    }
    return {q.x, p.y, q.y};
}

float IslandShape::edgeDistance(nu::Vec2 p) const {
    return field ? field->distance(field->walk, p * unit) / unit : -1.0f;
}

float IslandShape::landDistance(nu::Vec2 p) const {
    return field ? field->distance(field->land, p * unit) / unit : -1.0f;
}

nu::Vec2 IslandShape::outward(nu::Vec2 p) const {
    const float e = 0.5f / unit;
    const nu::Vec2 up{landDistance(p + nu::Vec2{e, 0.0f}) - landDistance(p - nu::Vec2{e, 0.0f}),
                      landDistance(p + nu::Vec2{0.0f, e}) - landDistance(p - nu::Vec2{0.0f, e})};
    const float len = glm::length(up);
    return len > 1.0e-5f ? -up / len : nu::Vec2{0.0f, 1.0f};
}

float IslandShape::height(nu::Vec2 p) const {
    return field ? field->sample(field->height, p * unit) / unit : 0.0f;
}

float IslandShape::side(nu::Vec2 p) const {
    return field ? field->sample(field->side, p * unit) : 0.0f;
}

float IslandShape::paved(nu::Vec2 p) const {
    return field ? field->sample(field->paved, p * unit) : 1.0f;
}

float IslandShape::sink(nu::Vec2 p) const {
    return field && !field->sink.empty() ? field->distance(field->sink, p * unit) / unit : -1.0e3f;
}

float IslandShape::headroom(nu::Vec2 p) const {
    float least = 1.0e6f;
    for (const HangingChain& c : chains) {
        const nu::Vec2 a = flat(c.from);
        const nu::Vec2 d = flat(c.to) - a;
        const float t = std::clamp(glm::dot(p * unit - a, d) / std::max(glm::dot(d, d), 1.0e-6f), 0.0f, 1.0f);
        const float aside = glm::length(p * unit - a - d * t);
        const float y = glm::mix(c.from.y, c.to.y, t) - 4.0f * c.sag * t * (1.0f - t);
        least = std::min(least, y - glm::mix(kChainHeadroom, kChainRoomOut, smooth(4.0f, 14.0f, glm::length(p * unit - a))) + 1.5f * std::max(0.0f, aside - 1.8f));
    }
    return least / unit;
}

float IslandShape::shore(nu::Vec2 p) const {
    return smooth(0.0f, -1.5f, side(p)) * smooth(1.6f, 0.4f, height(p) * unit) * smooth(9.0f, 1.0f, landDistance(p) * unit);
}

void IslandShape::bounds(nu::Vec2& outMin, nu::Vec2& outMax) const {
    outMin = nu::Vec2{1.0e9f};
    outMax = nu::Vec2{-1.0e9f};
    if (!field) {
        return;
    }
    for (const GroundEdge& e : field->walkEdge) {
        outMin = glm::min(outMin, glm::min(e.a, e.b) / unit);
        outMax = glm::max(outMax, glm::max(e.a, e.b) / unit);
    }
}

namespace {

[[nodiscard]] std::vector<GroundEdge> scaledEdges(std::vector<GroundEdge> edges, float unit) {
    for (GroundEdge& e : edges) {
        e.a /= unit;
        e.b /= unit;
    }
    return edges;
}

} // namespace

std::vector<GroundEdge> IslandShape::landEdges() const {
    return field ? scaledEdges(field->landEdge, unit) : std::vector<GroundEdge>{};
}

std::vector<GroundEdge> IslandShape::walkEdges() const {
    return field ? scaledEdges(field->walkEdge, unit) : std::vector<GroundEdge>{};
}

IslandShape IslandShape::scaled(float s) const {
    IslandShape out = *this;
    out.unit = unit / s;
    out.wallZ *= s;
    out.pathMin *= s;
    out.pathMax *= s;
    out.fallZ *= s;
    return out;
}

} // namespace nine
