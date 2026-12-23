#include "vale.hpp"

#include "arena_greybox.hpp"
#include "procgen.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

using procgen::hash01;
using procgen::range;

constexpr float kTau = 6.2831853f;
constexpr float kPatch = 2.5f;       ///< Side of one square of grass (m).
constexpr int kBlades = 1100;        ///< In one square, right by the camera.
constexpr float kGrassReach = 40.0f; ///< kGrassEnd in shaders/vale.slang.
constexpr float kPlainRadius = 236.0f; ///< Inside the sky dome (240 m).
constexpr float kWallHalfLength = 88.0f;
constexpr nu::Vec2 kPlainCentre{0.0f, -48.0f}; ///< x, z.

[[nodiscard]] float ease(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/// Blades sorted by rank, so the first half of a square is a square half as dense.
[[nodiscard]] MeshBuilder grassPatch(int variant, float share, int segments) {
    MeshBuilder out;
    const int side = static_cast<int>(std::ceil(std::sqrt(static_cast<float>(kBlades))));
    for (int k = 0; k < side * side; ++k) {
        const int id = variant * 5003 + k;
        const float rank = hash01(id, 901);
        if (rank >= share) {
            continue;
        }
        const nu::Vec2 cell{static_cast<float>(k % side), static_cast<float>(k / side)};
        const nu::Vec2 at = (cell + nu::Vec2{hash01(id, 902), hash01(id, 903)}) / static_cast<float>(side) * kPatch - kPatch * 0.5f;
        const float turn = range(id, 904, 0.0f, kTau);
        const float lean = turn + range(id, 905, 0.9f, 2.2f);
        const float height = range(id, 906, 0.20f, 0.40f);
        const float half = range(id, 907, 0.0075f, 0.0125f);
        const nu::Vec4 color{rank, hash01(id, 908), height, height * range(id, 909, 0.15f, 0.60f)};
        const auto first = static_cast<uint32_t>(out.verts.size());
        const auto vertex = [&](float across, float up) {
            nu::Vertex v;
            v.position = {at.x, height * up, at.y}; // the shader stands it up; the height is for the bounds
            v.normal = {std::cos(lean), 0.0f, std::sin(lean)};
            v.tangent = {std::cos(turn), 0.0f, std::sin(turn), 1.0f};
            v.uv = {across, up};
            v.color = color;
            out.verts.push_back(v);
        };
        for (int s = 0; s < segments; ++s) {
            const float up = static_cast<float>(s) / static_cast<float>(segments);
            const float w = half * (1.0f - 0.55f * up * up);
            vertex(-w, up);
            vertex(w, up);
        }
        vertex(0.0f, 1.0f);
        for (int s = 0; s < segments; ++s) {
            const uint32_t a = first + static_cast<uint32_t>(s) * 2;
            if (s + 1 < segments) {
                out.indices.insert(out.indices.end(), {a, a + 1, a + 2, a + 1, a + 3, a + 2});
            } else {
                out.indices.insert(out.indices.end(), {a, a + 1, a + 2});
            }
        }
    }
    return out;
}

/// One disc of ground with the wall standing in it, finer toward the middle.
[[nodiscard]] MeshBuilder plain(float edgeZ) {
    constexpr int kRings = 96;
    constexpr int kSectors = 192;
    MeshBuilder out;
    for (int r = 0; r <= kRings; ++r) {
        const float share = static_cast<float>(r) / static_cast<float>(kRings);
        const float radius = kPlainRadius * (0.12f * share + 0.88f * share * share * share);
        for (int s = 0; s <= kSectors; ++s) {
            const float a = static_cast<float>(s) / static_cast<float>(kSectors) * kTau;
            nu::Vec2 p = kPlainCentre + nu::Vec2{std::cos(a), std::sin(a)} * radius;
            if (std::abs(p.x) < kWallHalfLength && p.y > edgeZ) {
                p.y = edgeZ; // it stops at the wall's foot
            }
            constexpr float kStep = 0.5f;
            nu::Vertex v;
            v.position = {p.x, valeHeight(p.x, p.y), p.y};
            v.normal = glm::normalize(nu::Vec3{valeHeight(p.x - kStep, p.y) - valeHeight(p.x + kStep, p.y), 2.0f * kStep,
                                               valeHeight(p.x, p.y - kStep) - valeHeight(p.x, p.y + kStep)});
            out.verts.push_back(v);
        }
    }
    constexpr uint32_t kRow = kSectors + 1;
    for (uint32_t r = 0; r < kRings; ++r) {
        for (uint32_t s = 0; s < kSectors; ++s) {
            const uint32_t a = r * kRow + s;
            for (const std::array<uint32_t, 3>& tri : {std::array{a, a + 1, a + kRow}, std::array{a + 1, a + kRow + 1, a + kRow}}) {
                const nu::Vec3 u = out.verts[tri[1]].position - out.verts[tri[0]].position;
                const nu::Vec3 w = out.verts[tri[2]].position - out.verts[tri[0]].position;
                if (glm::length(glm::cross(u, w)) > 1.0e-5f) {
                    out.indices.insert(out.indices.end(), tri.begin(), tri.end());
                }
            }
        }
    }
    return out;
}

} // namespace

float valeHeight(float x, float z) {
    const float north = -33.0f - z;
    const auto hill = [&](float cx, float cz, float rx, float rz, float height) {
        const nu::Vec2 d{(x - cx) / rx, (z - cz) / rz};
        return height * std::exp(-glm::dot(d, d));
    };
    // One long hill falling from the right to the left behind a lower one, as on that old desktop.
    float hills = hill(62.0f, -128.0f, 58.0f, 46.0f, 19.0f) + hill(-66.0f, -150.0f, 60.0f, 50.0f, 13.0f) +
                  hill(-4.0f, -215.0f, 90.0f, 50.0f, 16.0f) + hill(-120.0f, -60.0f, 50.0f, 60.0f, 12.0f) +
                  hill(130.0f, -40.0f, 50.0f, 60.0f, 11.0f);
    hills += 0.9f * std::sin(x * 0.055f + 1.3f) * std::sin(z * 0.047f + 0.4f) + 0.35f * std::sin(x * 0.13f + z * 0.09f);
    const float beside = ease(4.0f, 34.0f, std::abs(x)) * glm::mix(0.35f, 1.0f, ease(0.0f, 45.0f, std::abs(north)));
    const float ahead = ease(36.0f, 100.0f, north);
    const float r = glm::length(nu::Vec2{x, z} - kPlainCentre);
    const float ring = 7.0f * ease(120.0f, 215.0f, r); // the world does not end on a line
    return hills * std::max(beside, ahead) + ring;
}

float grassDensity(float distance) {
    return glm::mix(1.0f, 0.14f, ease(5.0f, 30.0f, distance));
}

void Vale::build(nu::MeshFactory& meshes, const ArenaGreybox& arena) {
    planeZ_ = arena.gateCenter.z;
    edgeZ_ = planeZ_ - 0.80f;
    // What the wall leaves open. A little more than the holes themselves: the stone round them hides the rest.
    openings_ = {{-3.4f, 3.4f, 0.0f, 7.1f}};
    for (const nu::Vec3& w : arena.windows) {
        openings_.push_back({w.x - 0.80f, w.x + 0.80f, w.y - 1.10f, w.y + 1.25f});
    }
    ground_ = {};
    ground_.mesh = pool_.add(meshes, plain(edgeZ_));
    ground_.material.mapFlags = nu::kMapVale;
    ground_.blend = nu::BlendMode::Masked;
    ground_.castShadow = false;
    constexpr std::array<std::pair<float, int>, kLods> kLod{{{1.0f, 3}, {0.5f, 2}, {0.25f, 1}}}; // share, segments
    for (size_t v = 0; v < kVariants; ++v) {
        for (size_t l = 0; l < kLods; ++l) {
            [[maybe_unused]] const nu::GpuMesh* added = pool_.add(meshes, grassPatch(static_cast<int>(v), kLod[l].first, kLod[l].second));
            nu::GpuMesh& mesh = pool_.meshes.back();
            mesh.bounds.min -= nu::Vec3{0.4f, 0.2f, 0.4f}; // the wind and his feet bend it past its square
            mesh.bounds.max += nu::Vec3{0.4f, 0.1f, 0.4f};
            grass_[v][l] = &mesh;
        }
    }
}

void Vale::destroy(nu::MeshFactory& meshes) {
    pool_.destroy(meshes);
    grass_ = {};
    ground_ = {};
    openings_.clear();
}

bool Vale::visible(const nu::Vec3& eye, const nu::Vec3& at) const {
    if (eye.z <= planeZ_) {
        return true;
    }
    const float t = (planeZ_ - eye.z) / (at.z - eye.z);
    const nu::Vec3 cross = eye + (at - eye) * t;
    const float reach = kPatch * t; // the square's own size, as it falls on the wall
    return std::any_of(openings_.begin(), openings_.end(), [&](const nu::Vec4& o) {
        return cross.x > o.x - reach && cross.x < o.y + reach && cross.y > o.z - reach && cross.y < o.w + reach;
    });
}

void Vale::append(nu::RenderScene& scene, const nu::Camera& camera, float left, const nu::Vec3& feet) const {
    if (left <= 0.0f || ground_.mesh == nullptr) {
        return;
    }
    scene.veil.left = left;
    scene.veil.planeZ = planeZ_;
    scene.veil.openings = openings_;
    scene.veil.source = {0.0f, 0.0f, planeZ_ - 11.0f};
    scene.veil.feet = feet;
    scene.draws.push_back(ground_);

    const nu::Vec3 eye = camera.position();
    const int reach = static_cast<int>(std::ceil(kGrassReach / kPatch));
    const int cx = static_cast<int>(std::floor(eye.x / kPatch));
    const int row0 = std::max(0, static_cast<int>(std::floor((edgeZ_ - eye.z) / kPatch)) - reach);
    const int row1 = static_cast<int>(std::floor((edgeZ_ - eye.z) / kPatch)) + reach;
    for (int row = row0; row <= row1; ++row) {
        for (int col = cx - reach; col <= cx + reach; ++col) {
            const float x = (static_cast<float>(col) + 0.5f) * kPatch;
            const float z = edgeZ_ - (static_cast<float>(row) + 0.5f) * kPatch;
            const nu::Vec3 at{x, valeHeight(x, z), z};
            const float nearest = glm::distance(eye, at) - kPatch * 0.75f;
            if (nearest > kGrassReach || !visible(eye, at)) {
                continue;
            }
            const float density = grassDensity(std::max(nearest, 0.0f));
            const size_t lod = density > 0.5f ? 0 : density > 0.25f ? 1 : 2;
            const int id = row * 131 + col * 17;
            const auto variant = static_cast<size_t>(hash01(id, 911) * 2.999f);
            const float quarter = std::floor(hash01(id, 912) * 4.0f) * kTau * 0.25f;
            // Laid along the slope by a shear, so the blades still stand upright.
            const float half = kPatch * 0.5f;
            nu::Mat4 slope{1.0f};
            slope[0][1] = (valeHeight(x + half, z) - valeHeight(x - half, z)) / kPatch;
            slope[2][1] = (valeHeight(x, z + half) - valeHeight(x, z - half)) / kPatch;
            nu::DrawItem d = ground_;
            d.mesh = grass_[variant][lod];
            d.transform = glm::translate(nu::Mat4{1.0f}, at - nu::Vec3{0.0f, 0.02f, 0.0f}) * slope *
                          glm::rotate(nu::Mat4{1.0f}, quarter, nu::Vec3{0.0f, 1.0f, 0.0f});
            d.material.metallic = 1.0f;
            scene.draws.push_back(d);
        }
    }
}

void Vale::veilTruth(std::vector<nu::DrawItem>& draws, size_t first, bool shown, bool castShadow) {
    if (!shown) {
        draws.resize(first);
        return;
    }
    for (size_t i = first; i < draws.size(); ++i) {
        nu::DrawItem& d = draws[i];
        if (d.blend == nu::BlendMode::Opaque) {
            d.blend = nu::BlendMode::Masked;
            d.castShadow = d.castShadow && castShadow;
        } else {
            d.material.mapFlags += nu::kMapVeiled;
        }
    }
}

} // namespace nine
