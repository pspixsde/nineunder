#include "hive_fx.hpp"

#include "skin_mesh.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

constexpr size_t kMost = 320;
constexpr float kGravity = 14.0f;

} // namespace

void HiveFx::create(nu::MeshFactory& factory) {
    for (size_t s = 0; s < blobs_.size(); ++s) { // 1 across
        const float seed = static_cast<float>(s) * 2.7f + 0.4f;
        blobs_[s] = skin(factory, 11, 14, nu::Vec3{1.0f}, [&](int i, float a) {
            const float b = static_cast<float>(i) / 10.0f * 3.14159265f;
            const nu::Vec3 n{std::sin(b) * std::cos(a), std::cos(b), std::sin(b) * std::sin(a)};
            const float lump = 0.17f * std::sin(n.x * 3.1f + seed) * std::cos(n.y * 2.7f - seed) + 0.09f * std::sin(n.z * 5.0f + seed * 2.0f);
            return n * (0.5f * (1.0f + lump));
        });
    }
}

void HiveFx::destroy(nu::MeshFactory& meshes) {
    for (nu::GpuMesh& m : blobs_) {
        meshes.destroy(m);
    }
}

nu::Vec3 HiveFx::scatter() {
    const float x = unit(), y = unit(), z = unit();
    return nu::Vec3{x, y, z} * 2.0f - 1.0f;
}

void HiveFx::spray(const nu::Vec3& at, const nu::Vec3& dir, float speed, int count, float flesh, float size) {
    for (int i = 0; i < count && bits_.size() < kMost; ++i) {
        const float fast = unit();
        Bit b;
        b.position = at + scatter() * size;
        b.velocity = dir * (speed * (0.25f + 0.95f * fast * fast)) + scatter() * (0.30f * speed + 0.4f) + nu::Vec3{0.0f, 0.6f, 0.0f};
        const nu::Vec3 axis = scatter();
        b.axis = glm::length(axis) > 0.1f ? glm::normalize(axis) : nu::Vec3{0.0f, 1.0f, 0.0f};
        b.turn = 6.28f * unit();
        b.spin = 9.0f * (unit() * 2.0f - 1.0f);
        b.flesh = unit() < flesh;
        b.size = size * (0.35f + 0.9f * unit() * unit()) * (b.flesh ? 1.5f : 1.0f);
        b.lifetime = 2.6f + 3.0f * unit();
        b.shape = static_cast<int>(unit() * 2.99f);
        bits_.push_back(b);
    }
}

void HiveFx::update(float dt, const Terrain& ground) {
    for (Bit& b : bits_) {
        b.age += dt;
        if (b.lies >= 0.0f) {
            b.lies += dt;
            continue;
        }
        b.velocity.y -= kGravity * dt;
        b.velocity *= 1.0f - 0.6f * dt;
        b.position += b.velocity * dt;
        b.turn += b.spin * dt;
        const float floor = ground.surfaceHeight(b.position);
        if (b.velocity.y < 0.0f && b.position.y <= floor && b.position.y > floor - 0.6f) {
            b.position.y = floor;
            b.lies = 0.0f;
        }
    }
    std::erase_if(bits_, [](const Bit& b) { return b.age >= b.lifetime; });
}

void HiveFx::appendDraws(float back, std::vector<nu::DrawItem>& out) const {
    for (const Bit& b : bits_) {
        const float left = std::min(1.0f, (b.lifetime - b.age) * 0.9f);
        nu::DrawItem d;
        d.mesh = &blobs_[static_cast<size_t>(b.shape)];
        if (b.lies >= 0.0f) { // it slaps down flat
            const float flat = 1.0f - std::exp(-b.lies / 0.05f);
            const float wide = b.size * glm::mix(1.0f, b.flesh ? 1.25f : 1.9f, flat) * left;
            d.transform = glm::translate(nu::Mat4{1.0f}, b.position) * glm::rotate(nu::Mat4{1.0f}, b.turn, nu::Vec3{0.0f, 1.0f, 0.0f}) *
                          glm::scale(nu::Mat4{1.0f}, {wide, b.size * glm::mix(1.0f, b.flesh ? 0.55f : 0.22f, flat) * left, 0.8f * wide});
        } else {
            const float speed = glm::length(b.velocity);
            const nu::Vec3 along = speed > 0.1f ? b.velocity / speed : nu::Vec3{0.0f, 1.0f, 0.0f};
            const nu::Vec3 side = glm::normalize(glm::cross(along, std::abs(along.y) > 0.9f ? nu::Vec3{1.0f, 0.0f, 0.0f} : nu::Vec3{0.0f, 1.0f, 0.0f}));
            const nu::Quat to = glm::quat_cast(glm::mat3(side, along, glm::cross(side, along)));
            const float drawn = b.flesh ? 1.0f : 1.0f + 0.14f * speed;
            d.transform = glm::translate(nu::Mat4{1.0f}, b.position - b.velocity * back) * glm::mat4_cast(b.flesh ? glm::angleAxis(b.turn, b.axis) : to) *
                          glm::scale(nu::Mat4{1.0f}, nu::Vec3{1.0f, drawn, 1.0f} * b.size);
        }
        d.material.baseColor = b.flesh ? nu::Vec4{0.46f, 0.19f, 0.15f, 1.0f} : nu::Vec4{0.40f, 0.25f, 0.075f, 1.0f};
        d.material.roughness = b.flesh ? 0.30f : 0.12f;
        d.material.metallic = 0.0f;
        d.castShadow = b.size > 0.06f;
        out.push_back(d);
    }
}

} // namespace nine
