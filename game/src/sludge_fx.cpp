#include "sludge_fx.hpp"

#include "procgen.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

constexpr size_t kMaxDrops = 260;
constexpr size_t kMaxSplats = 72;
constexpr float kGravity = 13.0f;
constexpr float kTail = 0.95f;       ///< Longest a shot is drawn out behind its head (m).
constexpr float kHead = 0.105f;      ///< Radius of its head (m).
constexpr float kSpread = 0.16f;     ///< Seconds a splat takes to run out.
constexpr nu::Vec3 kFlesh{0.115f, 0.016f, 0.011f}; ///< Dissolving gut: dark, old red.

/// Turns +Z to `dir`.
nu::Mat4 facing(const nu::Vec3& at, const nu::Vec3& dir) {
    const nu::Vec3 side = std::abs(dir.y) < 0.95f ? nu::Vec3{0.0f, 1.0f, 0.0f} : nu::Vec3{1.0f, 0.0f, 0.0f};
    const nu::Vec3 x = glm::normalize(glm::cross(side, dir));
    return {nu::Vec4{x, 0.0f}, nu::Vec4{glm::cross(dir, x), 0.0f}, nu::Vec4{dir, 0.0f}, nu::Vec4{at, 1.0f}};
}

/// A closed surface from a grid of `rings` x `sides` points; the first and last ring are the ends.
template <typename Point>
nu::GpuMesh skin(nu::MeshFactory& factory, int rings, int sides, const nu::Vec3& color, Point&& point) {
    std::vector<nu::Vertex> v;
    std::vector<uint32_t> indices;
    for (int i = 0; i < rings; ++i) {
        for (int j = 0; j < sides; ++j) {
            nu::Vertex p{};
            p.position = point(i, static_cast<float>(j) / static_cast<float>(sides) * 6.2831853f);
            p.color = nu::Vec4{color, 1.0f};
            v.push_back(p);
        }
    }
    for (int i = 0; i + 1 < rings; ++i) {
        for (int j = 0; j < sides; ++j) {
            const auto a = static_cast<uint32_t>(i * sides + j);
            const auto b = static_cast<uint32_t>(i * sides + (j + 1) % sides);
            const auto n = static_cast<uint32_t>(sides);
            for (const uint32_t k : {a, b, a + n, b, b + n, a + n}) {
                indices.push_back(k);
            }
        }
    }
    // Outward normals, whichever way round the grid runs.
    nu::Vec3 middle{0.0f};
    float volume = 0.0f;
    for (size_t t = 0; t < indices.size(); t += 3) {
        const nu::Vec3 a = v[indices[t]].position, b = v[indices[t + 1]].position, c = v[indices[t + 2]].position;
        volume += glm::dot(a - middle, glm::cross(b - middle, c - middle));
    }
    if (volume < 0.0f) {
        for (size_t t = 0; t < indices.size(); t += 3) {
            std::swap(indices[t + 1], indices[t + 2]);
        }
    }
    for (size_t t = 0; t < indices.size(); t += 3) {
        const nu::Vec3 a = v[indices[t]].position, b = v[indices[t + 1]].position, c = v[indices[t + 2]].position;
        const nu::Vec3 n = glm::cross(b - a, c - a);
        for (int k = 0; k < 3; ++k) {
            v[indices[t + static_cast<size_t>(k)]].normal += n;
        }
    }
    for (nu::Vertex& p : v) {
        p.normal = glm::length(p.normal) > 1.0e-9f ? glm::normalize(p.normal) : nu::Vec3{0.0f, 1.0f, 0.0f};
    }
    return factory.create(v, indices);
}

nu::DrawItem sludge(const nu::GpuMesh& mesh, const nu::Mat4& transform, float mode) {
    nu::DrawItem d;
    d.mesh = &mesh;
    d.transform = transform;
    d.material.baseColor = {0.0f, 0.0f, 0.0f, 1.0f};
    d.material.metallic = mode;
    d.material.mapFlags = nu::kMapSludge;
    d.castShadow = false;
    if (mode > 0.5f) {
        d.blend = nu::BlendMode::Alpha;
    }
    return d;
}

} // namespace

void SludgeFx::create(nu::MeshFactory& factory) {
    box_ = factory.createCube(1.0f);
    plane_ = factory.createPlane(1.0f);
    for (size_t s = 0; s < gobbets_.size(); ++s) { // lumpy drops, 1 across
        const float seed = static_cast<float>(s) * 2.3f;
        gobbets_[s] = skin(factory, 15, 20, nu::Vec3{1.0f}, [&](int i, float a) {
            const float b = static_cast<float>(i) / 14.0f * 3.14159265f;
            const nu::Vec3 n{std::sin(b) * std::cos(a), std::cos(b), std::sin(b) * std::sin(a)};
            const float lump = 0.12f * std::sin(n.x * 2.6f + seed) * std::cos(n.y * 2.2f - seed * 1.7f) +
                               0.06f * std::sin(n.z * 3.9f + n.x * 1.7f + seed * 3.1f);
            const float drawn = n.z < 0.0f ? 1.0f + 0.5f * n.z * n.z * n.z * n.z : 1.0f; // a tail, away from where it flies
            const float thin = n.z < 0.0f ? 1.0f - 0.35f * n.z * n.z : 1.0f;
            return nu::Vec3{n.x * thin, n.y * thin, n.z * drawn} * (0.5f * (1.0f + lump));
        });
    }
    for (size_t s = 0; s < guts_.size(); ++s) { // a length of gut, pinched every few centimetres; 1 long
        const float seed = static_cast<float>(s) * 1.9f + 0.6f;
        const float coil = s == 1 ? 6.6f : 3.4f + 1.1f * static_cast<float>(s);
        const auto along = [&](float t) {
            const float a = t * coil + seed;
            const float r = 0.17f + 0.07f * std::sin(t * 7.0f + seed);
            return nu::Vec3{r * std::cos(a), (t - 0.5f) * 0.62f + 0.05f * std::sin(t * 11.0f), r * std::sin(a)};
        };
        constexpr int kRings = 34;
        guts_[s] = skin(factory, kRings, 9, nu::Vec3{1.0f}, [&](int i, float a) {
            const float t = static_cast<float>(i) / (kRings - 1);
            const nu::Vec3 tangent = glm::normalize(along(t + 0.01f) - along(t - 0.01f));
            const nu::Vec3 x = glm::normalize(glm::cross(tangent, nu::Vec3{0.31f, 0.2f, 0.93f}));
            const nu::Vec3 y = glm::cross(tangent, x);
            const float end = std::sqrt(std::clamp(std::min(t, 1.0f - t) * 14.0f, 0.0f, 1.0f));
            const float ragged = 1.0f - 0.55f * std::max(0.0f, t - 0.75f) * 4.0f;     // one end dissolved to a thread
            const float r = (0.075f + 0.022f * std::sin(t * 41.0f + seed)) * end * ragged;
            return along(t) + (x * std::cos(a) + y * std::sin(a)) * r;
        });
    }
}

void SludgeFx::destroy(nu::MeshFactory& meshes) {
    meshes.destroy(box_);
    meshes.destroy(plane_);
    for (nu::GpuMesh& m : gobbets_) {
        meshes.destroy(m);
    }
    for (nu::GpuMesh& m : guts_) {
        meshes.destroy(m);
    }
}

void SludgeFx::reset() {
    drops_.clear();
    splats_.clear();
}

nu::Vec3 SludgeFx::scatter() {
    const float x = unit(), y = unit(), z = unit();
    return nu::Vec3{x, y, z} * 2.0f - 1.0f;
}

void SludgeFx::add(const Drop& drop) {
    if (drops_.size() >= kMaxDrops) {
        return;
    }
    Drop d = drop;
    const nu::Vec3 axis = scatter();
    d.axis = glm::length(axis) > 0.1f ? glm::normalize(axis) : nu::Vec3{0.0f, 1.0f, 0.0f};
    d.turn = 6.28f * unit();
    d.spin = (d.gut >= 0 ? 7.0f : 4.0f) * (unit() * 2.0f - 1.0f);
    d.shape = static_cast<int>(unit() * 2.99f);
    drops_.push_back(d);
}

void SludgeFx::add(const Splat& splat) {
    if (splats_.size() >= kMaxSplats) {
        splats_.erase(splats_.begin());
    }
    Splat s = splat;
    s.turn = 6.28f * unit();
    s.seed = 40.0f * unit();
    splats_.push_back(s);
}

void SludgeFx::retch(const nu::Vec3& at, const nu::Vec3& dir) {
    for (int i = 0; i < 18; ++i) {
        const float fast = unit();
        Drop d;
        d.position = at + scatter() * 0.03f;
        d.velocity = dir * (2.0f + 8.0f * fast * fast) + scatter() * (0.7f + 0.9f * fast) + nu::Vec3{0.0f, 0.7f, 0.0f};
        d.size = 0.017f + 0.036f * unit() * unit();
        add(d);
    }
    Drop gut;
    gut.position = at;
    gut.velocity = dir * (3.0f + 2.5f * unit()) + scatter() * 0.8f + nu::Vec3{0.0f, 1.1f, 0.0f};
    gut.gut = static_cast<int>(unit() * 2.99f);
    gut.size = 0.12f + 0.06f * unit();
    gut.lifetime = 5.0f;
    add(gut);
}

void SludgeFx::drool(const nu::Vec3& at, const nu::Vec3& dir, float heave, float dt) {
    droolDue_ += dt * (10.0f + 45.0f * heave * heave);
    while (droolDue_ >= 1.0f) {
        droolDue_ -= 1.0f;
        Drop d;
        d.position = at + scatter() * 0.035f;
        d.velocity = dir * (0.3f + 1.0f * heave * unit()) + scatter() * 0.25f;
        d.size = 0.014f + 0.026f * unit() * (0.5f + heave);
        add(d);
    }
}

void SludgeFx::shed(const nu::Vec3& tail, const nu::Vec3& velocity, float dt) {
    shedDue_ += dt * 38.0f;
    while (shedDue_ >= 1.0f) {
        shedDue_ -= 1.0f;
        Drop d;
        d.position = tail + scatter() * 0.055f - velocity * (dt * unit());
        d.velocity = velocity * (0.25f + 0.35f * unit()) + scatter() * 0.7f;
        d.size = 0.015f + 0.028f * unit() * unit();
        add(d);
    }
}

void SludgeFx::splash(const nu::Vec3& at, const nu::Vec3& normal, bool splat) {
    for (int i = 0; i < 24; ++i) {
        const float fast = unit();
        nu::Vec3 out = scatter();
        out -= normal * std::min(0.0f, glm::dot(out, normal)); // off the surface, mostly along it
        Drop d;
        d.position = at + normal * 0.06f + out * 0.08f;
        d.velocity = out * (1.2f + 3.2f * fast) + normal * (0.8f + 2.6f * unit());
        d.size = 0.016f + 0.040f * unit() * unit();
        add(d);
    }
    for (int i = 0; i < 2; ++i) {
        Drop gut;
        gut.position = at + normal * 0.10f;
        gut.velocity = scatter() * 1.1f + normal * (0.8f + 0.8f * unit());
        gut.gut = static_cast<int>(unit() * 2.99f);
        gut.size = 0.14f + 0.08f * unit();
        gut.lifetime = 7.0f;
        add(gut);
    }
    if (splat) {
        Splat s;
        s.position = at;
        s.normal = normal;
        s.radius = (normal.y > 0.7f ? 0.68f : 0.45f) * (0.85f + 0.35f * unit());
        add(s);
    }
}

void SludgeFx::update(float dt, const Terrain& ground) {
    for (Splat& s : splats_) {
        s.age += dt;
    }
    std::erase_if(splats_, [](const Splat& s) { return s.age >= s.lifetime; });
    std::vector<Splat> fresh;
    for (Drop& d : drops_) {
        d.age += dt;
        if (d.landed) {
            continue;
        }
        d.velocity.y -= kGravity * dt;
        d.velocity *= 1.0f - 0.5f * dt;
        d.position += d.velocity * dt;
        d.turn += d.spin * dt;
        const float floor = ground.surfaceHeight(d.position);
        const float lie = d.gut >= 0 ? 0.16f * d.size : 0.0f;
        if (d.velocity.y < 0.0f && d.position.y <= floor + lie && d.position.y > floor - 0.6f) {
            d.position.y = floor + lie;
            d.landed = true;
            if (d.gut < 0) { // a drop becomes a spot
                d.age = d.lifetime;
                if (d.size > 0.024f) {
                    Splat s;
                    s.position = d.position;
                    s.radius = d.size * 3.6f;
                    s.lifetime = 4.5f;
                    fresh.push_back(s);
                }
            }
        }
    }
    std::erase_if(drops_, [](const Drop& d) { return d.age >= d.lifetime; });
    for (const Splat& s : fresh) {
        add(s);
    }
}

void SludgeFx::appendShot(const nu::Vec3& at, const nu::Vec3& velocity, float travelled, float seed,
                          std::vector<nu::DrawItem>& out) const {
    const nu::Vec3 dir = velocity / std::max(glm::length(velocity), 1.0e-3f);
    const float tail = std::clamp(travelled, 0.05f, kTail);
    constexpr float kRoom = 0.17f; // wobble and lumps beyond the head's radius
    const float length = tail + 2.0f * (kHead + kRoom);
    const float toHead = 0.5f * length - kHead - kRoom;
    const float wide = 2.0f * (kHead + kRoom);
    nu::DrawItem rope = sludge(box_, facing(at - dir * toHead, dir) * glm::scale(nu::Mat4{1.0f}, nu::Vec3{wide, wide, length}), 1.0f);
    rope.material.rim = {tail, seed, kHead, toHead};
    rope.material.baseColor = nu::Vec4{kFlesh * 2.0f, 1.0f}; // the gut wound into it
    out.push_back(rope);
}

void SludgeFx::appendDraws(float back, std::vector<nu::DrawItem>& out) const {
    for (const Splat& s : splats_) {
        const float age = std::max(0.0f, s.age - back);
        const float life = age / s.lifetime;
        const nu::Vec3 n = s.normal;
        nu::Vec3 x, z;
        if (n.y > 0.7f) {
            const nu::Vec3 ref{std::cos(s.turn), 0.0f, std::sin(s.turn)};
            z = glm::normalize(ref - n * glm::dot(ref, n));
        } else { // its +Z hangs down the wall
            const nu::Vec3 down{0.0f, -1.0f, 0.0f};
            z = glm::normalize(down - n * glm::dot(down, n));
        }
        x = glm::cross(n, z);
        const float run = n.y > 0.7f ? 0.0f : std::min(1.0f, age / 3.0f);
        const float size = 2.0f * s.radius;
        const float spread = 1.0f - std::pow(1.0f - std::min(1.0f, age / kSpread), 3.0f);
        nu::DrawItem d = sludge(plane_, {nu::Vec4{x * size, 0.0f}, nu::Vec4{n, 0.0f}, nu::Vec4{z * size, 0.0f},
                                         nu::Vec4{s.position + n * 0.028f, 1.0f}}, 2.0f);
        const float dry = std::clamp((life - 0.55f) / 0.45f, 0.0f, 1.0f);
        d.material.rim = {s.seed, spread, dry * dry * (3.0f - 2.0f * dry), run};
        out.push_back(d);
    }
    for (const Drop& d : drops_) {
        const float left = std::min(1.0f, (d.lifetime - d.age) * 1.4f);
        const nu::Vec3 at = d.landed ? d.position : d.position - d.velocity * back;
        if (d.gut >= 0) { // it goes the way the rest went: dissolves
            nu::DrawItem gut = sludge(guts_[static_cast<size_t>(d.gut)],
                                      glm::translate(nu::Mat4{1.0f}, at) * glm::rotate(nu::Mat4{1.0f}, d.turn, d.axis) *
                                          glm::scale(nu::Mat4{1.0f}, nu::Vec3{d.size * left}), 0.0f);
            gut.material.baseColor = nu::Vec4{kFlesh, 1.0f};
            out.push_back(gut);
            continue;
        }
        const float speed = glm::length(d.velocity);
        const nu::Vec3 along = speed > 0.1f ? d.velocity / speed : nu::Vec3{0.0f, 0.0f, 1.0f};
        out.push_back(sludge(gobbets_[static_cast<size_t>(d.shape)],
                             facing(at, along) * glm::rotate(nu::Mat4{1.0f}, d.turn, nu::Vec3{0.0f, 0.0f, 1.0f}) *
                                 glm::scale(nu::Mat4{1.0f}, nu::Vec3{1.0f, 1.0f, 1.0f + 0.16f * speed} * d.size), 0.0f));
    }
}

} // namespace nine
