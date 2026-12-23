#include "fissures.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_map>

namespace nine {
namespace {

constexpr float kOpen = 0.045f;     // m: a plate's edge this near the core borders an open crack
constexpr float kPlateReach = 0.07f; // m: the rock round a crack that says which way is out
constexpr float kApart = 0.15f;     // m between the middles of two fissures
constexpr float kHandApart = 0.07f;
constexpr float kLength = 0.12f;    // m from a fissure's middle to its furthest root
constexpr float kRootApart = 0.028f;
constexpr size_t kMaxRoots = 7;

/// Points in cubes of `size`, for looking up neighbours.
class Cells {
public:
    explicit Cells(float size) : size_(size) {}
    void add(const nu::Vec3& p, uint32_t id) { cells_[key(cell(p))].push_back(id); }
    /// Calls `visit(id)` for everything in the cell of `p` and those round it.
    template <typename Visit>
    void around(const nu::Vec3& p, Visit&& visit) const {
        const glm::ivec3 c = cell(p);
        for (int x = -1; x <= 1; ++x) {
            for (int y = -1; y <= 1; ++y) {
                for (int z = -1; z <= 1; ++z) {
                    if (const auto it = cells_.find(key(c + glm::ivec3{x, y, z})); it != cells_.end()) {
                        for (const uint32_t id : it->second) {
                            visit(id);
                        }
                    }
                }
            }
        }
    }

private:
    [[nodiscard]] glm::ivec3 cell(const nu::Vec3& p) const { return glm::ivec3{glm::floor(p / size_)}; }
    [[nodiscard]] static int64_t key(const glm::ivec3& c) {
        return ((static_cast<int64_t>(c.x) + 1024) << 24) | ((static_cast<int64_t>(c.y) + 1024) << 12) | (static_cast<int64_t>(c.z) + 1024);
    }
    float size_;
    std::unordered_map<int64_t, std::vector<uint32_t>> cells_;
};

enum class Zone { Body, Hand, None };

Zone zoneOf(const std::string& joint) {
    constexpr const char* kHand[] = {"hand_", "thumb_", "index_", "middle_", "ring_", "pinky_"};
    constexpr const char* kNone[] = {"Head", "neck_", "jaw", "tasset", "skirt", "ball_", "foot_", "toe"};
    const auto starts = [&](const char* prefix) { return joint.starts_with(prefix); };
    if (std::any_of(std::begin(kNone), std::end(kNone), starts)) {
        return Zone::None;
    }
    return std::any_of(std::begin(kHand), std::end(kHand), starts) ? Zone::Hand : Zone::Body;
}

float distance2(const nu::Vec3& a, const nu::Vec3& b) {
    const nu::Vec3 d = a - b;
    return glm::dot(d, d);
}

} // namespace

nu::Mat4 SkinPoint::blend(std::span<const nu::Mat4> palette) const {
    nu::Mat4 m{0.0f};
    for (int k = 0; k < 4; ++k) {
        if (skin.weights[k] > 0.0f && skin.joints[k] < palette.size()) {
            m += palette[skin.joints[k]] * skin.weights[k];
        }
    }
    return m;
}

std::vector<Fissure> findFissures(std::span<const nu::Vertex> vertices, std::span<const nu::VertexSkin> skin,
                                  const nu::Skeleton& skeleton) {
    // Vertex colour: r = 1 at a plate's edge, g = 0 rock / 0.5 cloth / 1 core, b = depth down a crack.
    Cells core(kOpen);
    Cells rock(kPlateReach);
    std::vector<uint32_t> edges;
    for (uint32_t i = 0; i < vertices.size() && i < skin.size(); ++i) {
        const nu::Vertex& v = vertices[i];
        if (v.color.y > 0.9f) {
            core.add(v.position, i);
        } else if (v.color.y < 0.1f && v.color.z < 0.35f) {
            rock.add(v.position, i);
            if (v.color.x > 0.9f) {
                edges.push_back(i);
            }
        }
    }

    struct Lip {
        SkinPoint point;
        Zone zone = Zone::Body;
    };
    std::vector<Lip> lips;
    for (const uint32_t i : edges) {
        const nu::Vec3 p = vertices[i].position;
        const nu::VertexSkin& s = skin[i];
        int main = 0;
        for (int k = 1; k < 4; ++k) {
            main = s.weights[k] > s.weights[main] ? k : main;
        }
        const Zone zone = s.joints[main] < skeleton.joints.size() ? zoneOf(skeleton.joints[s.joints[main]].name) : Zone::None;
        if (zone == Zone::None) {
            continue;
        }
        bool open = false;
        core.around(p, [&](uint32_t c) { open = open || distance2(p, vertices[c].position) < kOpen * kOpen; });
        if (!open) {
            continue;
        }
        nu::Vec3 out{0.0f};
        rock.around(p, [&](uint32_t r) {
            if (distance2(p, vertices[r].position) < kPlateReach * kPlateReach) {
                out += vertices[r].normal;
            }
        });
        if (glm::length(out) > 1.0e-3f) {
            lips.push_back({{p, glm::normalize(out), s}, zone});
        }
    }

    // Each fissure starts at the lip furthest from all the others, so they cover him evenly.
    std::vector<Fissure> found;
    for (const Zone zone : {Zone::Body, Zone::Hand}) {
        const float apart = zone == Zone::Hand ? kHandApart : kApart;
        std::vector<float> clear(lips.size(), 1.0e6f);
        for (size_t next = 0; next < lips.size();) {
            size_t best = lips.size();
            for (size_t i = 0; i < lips.size(); ++i) {
                if (lips[i].zone == zone && clear[i] > apart * apart && (best == lips.size() || clear[i] > clear[best])) {
                    best = i;
                }
            }
            if (best == lips.size()) {
                break;
            }
            next = best;
            const nu::Vec3 middle = lips[best].point.position;
            Fissure f;
            f.hand = zone == Zone::Hand;
            f.roots.push_back(lips[best].point);
            for (size_t i = 0; i < lips.size(); ++i) {
                const SkinPoint& p = lips[i].point;
                const float d = distance2(p.position, middle);
                clear[i] = std::min(clear[i], d);
                if (lips[i].zone == zone && d < kLength * kLength && f.roots.size() < kMaxRoots &&
                    glm::dot(p.normal, f.roots.front().normal) > 0.35f &&
                    std::all_of(f.roots.begin(), f.roots.end(), [&](const SkinPoint& r) {
                        return distance2(p.position, r.position) > kRootApart * kRootApart;
                    })) {
                    f.roots.push_back(p);
                }
            }
            if (f.roots.size() >= 3) { // a lone chink holds no fire
                found.push_back(std::move(f));
            }
        }
    }
    return found;
}

} // namespace nine
