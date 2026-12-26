// What a Warden's iron does (AbilityFx): the air a fast blade cuts, and the stone it breaks. No fire in it.
#include "ability_fx.hpp"

#include "game_math.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

constexpr nu::Vec3 kUp{0.0f, 1.0f, 0.0f};
constexpr nu::Vec3 kDust{3.0f, 2.85f, 2.6f}; // times the fog it is lit like
constexpr float kDustEvery = 0.6f; // m the toe goes between two puffs off the ground
constexpr float kDragHeight = 3.2f; // higher up than this it stirs nothing

} // namespace

void AbilityFx::createRibbon(nu::MeshFactory& factory) {
    constexpr int kAcross = 6; // enough that the uvs do not shear where the rows fan out
    std::vector<nu::Vertex> v;
    std::vector<nu::VertexSkin> skin;
    std::vector<uint32_t> indices;
    for (int row = 0; row < kRibbonRows; ++row) {
        for (int k = 0; k <= kAcross; ++k) {
            nu::Vertex p{};
            const float u = static_cast<float>(k) / kAcross;
            p.position = {u, 0.0f, 0.0f}; // from the heel (0) to the toe (1): the row's matrix says where they are
            p.normal = kUp;
            p.uv = {u, static_cast<float>(row) / (kRibbonRows - 1)};
            v.push_back(p);
            nu::VertexSkin s{};
            s.joints[0] = static_cast<uint16_t>(row);
            skin.push_back(s);
        }
    }
    for (int row = 0; row + 1 < kRibbonRows; ++row) {
        for (int k = 0; k < kAcross; ++k) {
            const auto a = static_cast<uint32_t>(row * (kAcross + 1) + k);
            const uint32_t b = a + kAcross + 1;
            indices.insert(indices.end(), {a, b, a + 1, a + 1, b, b + 1, a, a + 1, b, a + 1, b + 1, b}); // seen from either side
        }
    }
    ribbon_ = factory.createSkinned(v, skin, indices);
}

int AbilityFx::beginSlash(const nu::Vec3& heel, const nu::Vec3& toe, float seconds, float strength) {
    if (slashes_.size() >= kMaxSlashes) {
        slashes_.erase(slashes_.begin());
    }
    Slash slash;
    slash.id = nextWake_++;
    slash.lifetime = seconds;
    slash.strength = strength;
    slash.seed = 40.0f * unit();
    slash.edges.push_back({heel, toe, 0.0f});
    slashes_.push_back(slash);
    return slash.id;
}

void AbilityFx::extendSlash(int id, const nu::Vec3& heel, const nu::Vec3& toe, float age, float floor) {
    const auto slash = std::find_if(slashes_.begin(), slashes_.end(), [id](const Slash& s) { return s.id == id; });
    if (slash == slashes_.end()) {
        return;
    }
    const nu::Vec3 step = toe - slash->edges.back().toe;
    const float length = glm::length(step);
    if (length < 0.03f) { // the blade has all but stopped
        return;
    }
    slash->edges.push_back({heel, toe, age});
    if (toe.y - floor < kDragHeight && unit() < length / kDustEvery) { // the wind of it takes the dust off the ground
        const nu::Vec3 along{step.x / length, 0.0f, step.z / length};
        Smoke s;
        s.position = nu::Vec3{toe.x, floor + 0.15f + 0.25f * unit(), toe.z} + anywhere() * 0.3f;
        s.velocity = along * (4.0f + 4.0f * unit()) + kUp * (0.3f + 0.5f * unit());
        s.lifetime = 0.45f + 0.45f * unit();
        s.size = 0.8f + 0.5f * unit();
        s.density = 0.9f;
        s.color = kDust;
        addSmoke(s);
    }
}

void AbilityFx::appendSlashes(const SpriteView& view, float back, std::vector<nu::DrawItem>& out) const {
    for (size_t i = 0; i < slashes_.size() && i < kMaxSlashes; ++i) {
        const Slash& slash = slashes_[i];
        const std::vector<Slash::Edge>& edges = slash.edges;
        // As it stands at the moment drawn: the newest stretch grows with the blade, the oldest runs out behind it.
        const float oldest = std::min(edges.front().age - back, slash.lifetime);
        const float newest = std::max(edges.back().age - back, 0.0f);
        if (edges.size() < 2 || oldest - newest < 1.0e-3f) {
            continue;
        }
        std::array<nu::Mat4, kRibbonRows>& rows = ribbonRows_[i];
        std::array<nu::Vec3, kRibbonRows> heels;
        std::array<nu::Vec3, kRibbonRows> toes;
        size_t at = 0;
        for (int row = 0; row < kRibbonRows; ++row) {
            const float age = glm::mix(oldest, newest, static_cast<float>(row) / (kRibbonRows - 1));
            while (at + 2 < edges.size() && edges[at + 1].age - back > age) {
                ++at;
            }
            const Slash::Edge& a = edges[at];
            const Slash::Edge& b = edges[at + 1];
            const float k = std::clamp((a.age - back - age) / std::max(a.age - b.age, 1.0e-5f), 0.0f, 1.0f);
            heels[static_cast<size_t>(row)] = glm::mix(a.heel, b.heel, k);
            toes[static_cast<size_t>(row)] = glm::mix(a.toe, b.toe, k);
        }
        float length = 0.0f;
        for (size_t row = 0; row < rows.size(); ++row) {
            const nu::Vec3 toe = toes[row];
            const nu::Vec3 along = toes[std::min(row + 1, rows.size() - 1)] - toes[row > 0 ? row - 1 : 0];
            length += row > 0 ? glm::length(toe - toes[row - 1]) : 0.0f;
            // Edge-on the cut air would be a line: there it is opened toward the eye, about the way of the toe.
            nu::Vec3 across = toe - heels[row];
            const float wide = glm::length(across);
            const nu::Vec3 side = glm::cross(along, view.eye() - toe);
            if (const float s = glm::length(side); s > 1.0e-4f && wide > 1.0e-4f) {
                const float seen = glm::dot(across, side) / (s * wide);
                across += side * ((seen < 0.0f ? -1.0f : 1.0f) * 0.42f * wide * (1.0f - glm::smoothstep(0.10f, 0.60f, std::abs(seen))) / s);
            }
            rows[row] = nu::Mat4{nu::Vec4{across, 0.0f}, nu::Vec4{0.0f, 1.0f, 0.0f, 0.0f}, nu::Vec4{0.0f, 0.0f, 1.0f, 0.0f}, nu::Vec4{toe - across, 1.0f}};
        }
        nu::DrawItem d;
        d.mesh = &ribbon_;
        d.skinPalette = rows;
        d.transform = nu::Mat4{1.0f};
        d.material.baseColor = {0.90f, 0.96f, 1.0f, 0.85f * slash.strength};
        d.material.metallic = oldest / slash.lifetime;
        d.material.roughness = newest / slash.lifetime;
        d.material.rim = {slash.seed, length, 1.35f, 0.0f};
        d.material.mapFlags = nu::kMapSlash;
        d.blend = nu::BlendMode::Alpha;
        d.castShadow = false;
        out.push_back(d);
    }
}

void AbilityFx::smash(const nu::Vec3& at, const nu::Vec3& out, const nu::Vec3& along, float power, float floor) {
    const nu::Vec3 n = glm::normalize(out);
    const float big = std::sqrt(power);
    const auto away = [&](float narrow) { return glm::normalize(anywhere() + n * narrow); };
    for (int i = 0; i < static_cast<int>(13.0f * power); ++i) { // chips of the paving
        Chunk c;
        c.stone = true;
        c.heat = 0.0f;
        c.position = at + anywhere() * 0.15f + kUp * 0.05f;
        c.velocity = away(1.1f) * ((2.0f + 5.0f * unit()) * big) + kUp * (1.5f + 2.5f * unit());
        c.axis = anywhere();
        c.spin = 8.0f + 14.0f * unit();
        c.shape = {0.8f + 0.5f * unit(), 0.45f + 0.4f * unit(), 0.8f + 0.5f * unit()};
        c.lifetime = 0.8f + 0.9f * unit();
        c.size = (0.022f + 0.075f * unit() * unit()) * big;
        c.floor = floor;
        addChunk(c);
    }
    if (power >= 1.0f) {
        const nu::Vec3 side = glm::normalize(glm::cross(along, kUp));
        constexpr int kSlabs = 12;
        for (int i = 0; i < kSlabs; ++i) { // the slabs on both sides of the cut, thrown up out of it
            const float edge = i % 2 == 0 ? 1.0f : -1.0f;
            const float behind = (static_cast<float>(i) + 0.8f * unit()) / kSlabs; // 0 where it went in .. 1 back toward him
            Chunk c;
            c.rooted = true;
            c.stone = true;
            c.heat = 0.0f;
            c.position = at + along * (0.75f - 1.9f * behind) + side * (edge * (0.22f + 0.22f * unit()));
            c.axis = glm::normalize(along * edge + side * (0.25f * spread()) + kUp * (0.2f * spread()));
            c.angle = 0.45f + 0.55f * unit();
            c.spin = 6.2831853f * unit();
            c.shape = {0.9f + 0.5f * unit(), 0.32f + 0.22f * unit(), 0.8f + 0.6f * unit()};
            c.size = (0.20f + 0.20f * unit()) * (1.15f - 0.55f * behind) * big;
            c.lifetime = 2.6f + 1.1f * unit();
            c.floor = floor;
            addChunk(c);
        }
    }
    const int puffs = static_cast<int>(11.0f * power);
    for (int i = 0; i < puffs; ++i) { // dust: a ring of it along the ground, and some that hangs over the place
        const float a = 6.2831853f * (static_cast<float>(i) + unit()) / static_cast<float>(puffs);
        const nu::Vec3 d{std::cos(a), 0.0f, std::sin(a)};
        const bool ring = i % 3 != 0;
        Smoke s;
        s.position = at + d * (0.25f * big) + kUp * (0.12f + 0.2f * unit());
        s.velocity = ring ? d * ((4.0f + 3.0f * unit()) * big) + kUp * 0.2f : n * ((1.2f + 1.6f * unit()) * big) + anywhere() * 0.4f;
        s.lifetime = (ring ? 0.55f : 0.9f) + 0.6f * unit();
        s.size = (0.65f + 0.5f * unit()) * big;
        s.density = 1.9f; // the mist it is drawn as is thin, and thinner near the eye
        s.color = kDust;
        addSmoke(s);
    }
    for (int i = 0; i < static_cast<int>(12.0f * power); ++i) { // steel on stone
        Spark s;
        s.pale = true;
        s.position = at + n * 0.05f;
        s.velocity = away(0.8f) * ((4.0f + 9.0f * unit()) * big);
        s.lifetime = 0.10f + 0.16f * unit();
        s.size = 0.005f + 0.006f * unit();
        s.floor = floor;
        addSpark(s);
    }
}

void AbilityFx::snap(const nu::Vec3& at, const nu::Vec3& out, float power, float floor) {
    const nu::Vec3 n = glm::normalize(out);
    for (int i = 0; i < static_cast<int>(30.0f * power); ++i) {
        Spark s;
        s.pale = i % 3 != 0; // the rest are torn off hot, and fall
        s.position = at + anywhere() * 0.06f;
        s.velocity = glm::normalize(anywhere() + n * 0.5f) * (2.0f + 7.0f * unit() * unit()) + kUp * 1.2f;
        s.lifetime = s.pale ? 0.10f + 0.20f * unit() : 0.35f + 0.55f * unit();
        s.size = 0.006f + 0.007f * unit();
        s.floor = floor;
        addSpark(s);
    }
}

} // namespace nine
