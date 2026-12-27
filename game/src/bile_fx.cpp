#include "bile_fx.hpp"

#include "nu/render/material.hpp"
#include "skin_mesh.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

constexpr size_t kMaxFalling = 260;
constexpr size_t kMaxLying = 64;
constexpr float kGravity = 14.0f;
constexpr nu::Vec3 kBile{0.095f, 0.050f, 0.007f}; ///< Linear. No green in it.
constexpr nu::Vec3 kDried{0.030f, 0.014f, 0.005f};

nu::Mat4 frame(const nu::Vec3& at, const nu::Vec3& y, float turn) {
    const nu::Vec3 side = std::abs(y.y) < 0.95f ? nu::Vec3{0.0f, 1.0f, 0.0f} : nu::Vec3{1.0f, 0.0f, 0.0f};
    const nu::Vec3 x = glm::normalize(glm::cross(side, y));
    const nu::Vec3 z = glm::cross(x, y);
    const float c = std::cos(turn), s = std::sin(turn);
    return {nu::Vec4{x * c + z * s, 0.0f}, nu::Vec4{y, 0.0f}, nu::Vec4{z * c - x * s, 0.0f}, nu::Vec4{at, 1.0f}};
}

nu::DrawItem wet(const nu::GpuMesh& mesh, const nu::Mat4& transform, const nu::Vec3& color, float roughness) {
    nu::DrawItem d;
    d.mesh = &mesh;
    d.transform = transform;
    d.material.baseColor = nu::Vec4{color, 1.0f};
    d.material.roughness = roughness;
    d.material.metallic = 1.0f; // how strongly it shines
    d.material.rim = {0.80f, 0.52f, 0.22f, 0.05f};
    d.castShadow = false;
    return d;
}

} // namespace

void BileFx::create(nu::MeshFactory& factory) {
    for (size_t s = 0; s < drops_.size(); ++s) { // 1 across, its tail up
        const float seed = 1.7f * static_cast<float>(s) + 0.4f;
        drops_[s] = skin(factory, 13, 14, nu::Vec3{1.0f}, [&](int i, float a) {
            const float b = static_cast<float>(i) / 12.0f * 3.14159265f;
            const nu::Vec3 n{std::sin(b) * std::cos(a), std::cos(b), std::sin(b) * std::sin(a)};
            const float lump = 1.0f + 0.13f * std::sin(3.0f * n.x + seed) * std::cos(2.6f * n.z - seed);
            const float tail = std::max(0.0f, n.y);
            return nu::Vec3{n.x * (1.0f - 0.45f * tail), n.y * (1.0f + 0.7f * tail * tail), n.z * (1.0f - 0.45f * tail)} * (0.5f * lump);
        });
    }
    plane_ = factory.createPlane(1.0f);
}

void BileFx::destroy(nu::MeshFactory& meshes) {
    for (nu::GpuMesh& m : drops_) {
        meshes.destroy(m);
    }
    meshes.destroy(plane_);
}

void BileFx::reset() {
    falling_.clear();
    lying_.clear();
}

nu::Vec3 BileFx::scatter() {
    const float x = unit(), y = unit(), z = unit();
    return nu::Vec3{x, y, z} * 2.0f - 1.0f;
}

void BileFx::add(const Drop& drop) {
    if (falling_.size() < kMaxFalling) {
        falling_.push_back(drop);
        falling_.back().turn = 6.28f * unit();
        falling_.back().shape = static_cast<int>(2.99f * unit());
    }
}

void BileFx::add(const Puddle& puddle) {
    if (lying_.size() >= kMaxLying) {
        lying_.erase(std::min_element(lying_.begin(), lying_.end(), [](const Puddle& a, const Puddle& b) { return a.radius < b.radius; }));
    }
    lying_.push_back(puddle);
    lying_.back().turn = 6.28f * unit();
    lying_.back().seed = 40.0f * unit();
}

void BileFx::drip(const nu::Vec3& at, float size) {
    Drop d;
    d.position = at + scatter() * 0.02f;
    d.velocity = scatter() * 0.12f;
    d.size = size * (0.7f + 0.6f * unit());
    add(d);
}

void BileFx::splash(const nu::Vec3& at, const nu::Vec3& normal, float size, bool stays) {
    const int count = static_cast<int>(22.0f * size) + 5;
    for (int i = 0; i < count; ++i) {
        const float fast = unit();
        nu::Vec3 out = scatter();
        out -= normal * std::min(0.0f, glm::dot(out, normal));
        Drop d;
        d.position = at + normal * 0.08f + out * (0.12f * size);
        d.velocity = (out * (1.4f + 3.4f * fast) + normal * (1.0f + 3.0f * unit())) * (0.6f + 0.5f * size);
        d.size = (0.028f + 0.085f * unit() * unit()) * (0.7f + 0.4f * size);
        add(d);
    }
    if (stays) {
        Puddle p;
        p.position = at;
        p.normal = normal;
        p.radius = 0.62f * size * (0.85f + 0.3f * unit());
        add(p);
    }
}

void BileFx::burst(const nu::Vec3& ground, float radius, const Terrain& terrain) {
    for (int i = 0; i < 70; ++i) {
        const float a = 6.2831853f * (static_cast<float>(i) + unit()) / 70.0f;
        const nu::Vec3 out{std::cos(a), 0.0f, std::sin(a)};
        const float fast = unit();
        Drop d;
        d.position = ground + out * (0.5f * radius) + nu::Vec3{0.0f, 0.15f + 0.2f * unit(), 0.0f};
        d.velocity = out * (2.0f + 5.5f * fast) + nu::Vec3{0.0f, 1.2f + 4.2f * unit() * (1.0f - 0.4f * fast), 0.0f};
        d.size = 0.045f + 0.085f * unit() * unit();
        add(d);
    }
    for (int i = 0; i < 9; ++i) {
        const float a = 6.2831853f * (static_cast<float>(i) + 0.7f * unit()) / 9.0f;
        const float r = radius * (0.35f + 0.6f * unit());
        nu::Vec3 at = ground + nu::Vec3{std::cos(a) * r, 0.0f, std::sin(a) * r};
        at.y = terrain.surfaceHeight(at);
        if (std::abs(at.y - ground.y) < 0.5f) {
            puddle(at, 0.35f + 0.45f * unit(), 0.25f, 9.0f);
        }
    }
}

void BileFx::puddle(const nu::Vec3& ground, float radius, float spread, float seconds) {
    Puddle p;
    p.position = ground;
    p.radius = radius;
    p.spread = spread;
    p.lifetime = seconds;
    add(p);
}

void BileFx::update(float dt, const Terrain& ground) {
    for (Puddle& p : lying_) {
        p.age += dt;
    }
    std::erase_if(lying_, [](const Puddle& p) { return p.age >= p.lifetime; });
    std::vector<Puddle> fresh;
    for (Drop& d : falling_) {
        d.age += dt;
        d.velocity.y -= kGravity * dt;
        d.velocity *= 1.0f - 0.35f * dt;
        d.position += d.velocity * dt;
        const float floor = ground.surfaceHeight(d.position);
        if (d.velocity.y < 0.0f && d.position.y <= floor && d.position.y > floor - 0.8f) {
            d.age = 1.0e6f;
            if (d.size > 0.055f) {
                Puddle p;
                p.position = {d.position.x, floor, d.position.z};
                p.radius = 2.8f * d.size;
                p.lifetime = 4.0f + 2.0f * unit();
                fresh.push_back(p);
            }
        }
    }
    std::erase_if(falling_, [](const Drop& d) { return d.age >= 4.0f; });
    for (const Puddle& p : fresh) {
        add(p);
    }
}

void BileFx::appendDraws(float back, std::vector<nu::DrawItem>& out) const {
    for (const Puddle& p : lying_) {
        const float age = std::max(0.0f, p.age - back);
        const float spread = 1.0f - std::pow(1.0f - std::min(1.0f, age / p.spread), 3.0f);
        const float dry = glm::smoothstep(0.55f, 1.0f, age / p.lifetime);
        const nu::Vec3 n = p.normal;
        const bool level = n.y > 0.7f; // on a wall it runs down
        const nu::Vec3 way = level ? nu::Vec3{std::cos(p.turn), 0.0f, std::sin(p.turn)} : nu::Vec3{0.0f, -1.0f, 0.0f};
        const nu::Vec3 z = glm::normalize(way - n * glm::dot(way, n));
        const float size = 3.0f * p.radius;
        nu::DrawItem d;
        d.mesh = &plane_;
        d.transform = {nu::Vec4{glm::cross(n, z) * size, 0.0f}, nu::Vec4{n, 0.0f}, nu::Vec4{z * size, 0.0f}, nu::Vec4{p.position + n * 0.028f, 1.0f}};
        d.material.mapFlags = nu::kMapSludge;
        d.material.metallic = 2.0f;
        d.material.baseColor = nu::Vec4{glm::mix(kBile, kDried, dry), 1.0f};
        d.material.rim = {p.seed, spread, dry, level ? 0.0f : std::min(1.0f, age / 3.0f)};
        d.blend = nu::BlendMode::Alpha;
        d.castShadow = false;
        out.push_back(d);
    }
    for (const Drop& d : falling_) {
        const float speed = glm::length(d.velocity);
        const nu::Vec3 tail = speed > 0.2f ? -d.velocity / speed : nu::Vec3{0.0f, 1.0f, 0.0f};
        const float drawn = 1.0f + 0.14f * std::min(speed, 9.0f);
        out.push_back(wet(drops_[static_cast<size_t>(d.shape)], frame(d.position - d.velocity * back, tail, d.turn) *
                              glm::scale(nu::Mat4{1.0f}, nu::Vec3{d.size / std::sqrt(drawn), d.size * drawn, d.size / std::sqrt(drawn)}), kBile, 0.12f));
    }
}

} // namespace nine
