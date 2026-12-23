// The barrier (E), part of AbilityFx: a thin shell of molten glass round him, broken plates of crust riding in its
// skin. It burns up from the ground, ripples where it is struck, and at the end burns away or bursts. The look
// itself is kMapBarrier in shaders/mesh.slang; the shape of its states in time is here.
#include "ability_fx.hpp"

#include "game_math.hpp"
#include "procgen.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

constexpr float kRadius = 1.5f;
constexpr float kLift = 0.12f;     // m its middle is above his
constexpr float kClash = 0.10f;    // s until his forearms meet: nothing before that
constexpr float kRaise = 0.42f;    // s it takes to burn up from the ground
constexpr float kDissolve = 0.95f; // s to burn away
constexpr float kBurst = 0.34f;    // s until the last of it is gone when it breaks
constexpr float kRipple = 0.9f;    // s a hit shows
constexpr nu::Vec3 kUp{0.0f, 1.0f, 0.0f};

/// A unit ball whose own origin lies at its nearest point (`side` = 1, seen from outside) or its furthest (-1, seen
/// from inside): blended draws are sorted by origin, and he belongs between the two. uv.x = side.
void buildShell(float side, std::vector<nu::Vertex>& v, std::vector<uint32_t>& indices) {
    constexpr int kRings = 40;
    constexpr int kSides = 72;
    v.clear();
    indices.clear();
    for (int i = 0; i <= kRings; ++i) {
        const float a = 3.14159265f * static_cast<float>(i) / kRings;
        for (int j = 0; j <= kSides; ++j) {
            const float b = 6.2831853f * static_cast<float>(j) / kSides;
            const nu::Vec3 n{std::sin(a) * std::cos(b), std::cos(a), -std::sin(a) * std::sin(b)};
            nu::Vertex p{};
            p.position = n - nu::Vec3{0.0f, 0.0f, side};
            p.normal = n;
            p.uv = {side, 0.0f};
            v.push_back(p);
        }
    }
    for (int i = 0; i < kRings; ++i) {
        for (int j = 0; j < kSides; ++j) {
            const auto a = static_cast<uint32_t>(i * (kSides + 1) + j);
            const uint32_t b = a + kSides + 1;
            if (side > 0.0f) {
                indices.insert(indices.end(), {a, b, a + 1, a + 1, b, b + 1});
            } else {
                indices.insert(indices.end(), {a, a + 1, b, a + 1, b + 1, b});
            }
        }
    }
}

/// A splinter of the shell: a flat plate in XZ with four or five uneven corners and a chipped rim, about 1 across.
void buildSplinter(int seed, std::vector<nu::Vertex>& v, std::vector<uint32_t>& indices) {
    v.clear();
    indices.clear();
    const int corners = 4 + seed % 2;
    std::vector<nu::Vec3> top;
    std::vector<nu::Vec3> bottom;
    for (int k = 0; k < corners; ++k) {
        const float a = 6.2831853f * (static_cast<float>(k) + procgen::range(seed * 17 + k, 821, -0.3f, 0.3f)) / static_cast<float>(corners);
        const float r = procgen::range(seed * 17 + k, 822, 0.45f, 1.05f);
        const nu::Vec3 d{std::cos(a) * r, 0.0f, -std::sin(a) * r}; // counter-clockwise from above
        top.push_back(d * 0.86f + kUp * 0.07f);
        bottom.push_back(d - kUp * 0.07f);
    }
    const auto triangle = [&](const nu::Vec3& a, const nu::Vec3& b, const nu::Vec3& c) {
        const nu::Vec3 n = glm::normalize(glm::cross(b - a, c - a));
        for (const nu::Vec3& p : {a, b, c}) {
            indices.push_back(static_cast<uint32_t>(v.size()));
            v.push_back({p, n, {0.0f, 0.0f}});
        }
    };
    for (size_t k = 0; k < top.size(); ++k) {
        const size_t next = (k + 1) % top.size();
        triangle(kUp * 0.07f, top[k], top[next]);
        triangle(kUp * -0.07f, bottom[next], bottom[k]);
        triangle(bottom[k], bottom[next], top[next]);
        triangle(bottom[k], top[next], top[k]);
    }
}

} // namespace

void AbilityFx::createShell(nu::MeshFactory& factory) {
    std::vector<nu::Vertex> v;
    std::vector<uint32_t> indices;
    for (size_t i = 0; i < shells_.size(); ++i) {
        buildShell(i == 0 ? -1.0f : 1.0f, v, indices);
        shells_[i] = factory.create(v, indices);
    }
    for (size_t i = 0; i < splinters_.size(); ++i) {
        buildSplinter(static_cast<int>(i) + 1, v, indices);
        splinters_[i] = factory.create(v, indices);
    }
}

void AbilityFx::raiseBarrier(const nu::Vec3& centre, float floor) {
    barrier_ = Barrier{};
    barrier_.centre = centre + kUp * kLift;
    barrier_.floor = floor;
    barrier_.state = Barrier::State::Up;
    barrier_.seed = 40.0f * unit();
}

nu::Vec3 AbilityFx::onBarrier(const nu::Vec3& direction) const {
    return barrier_.centre + direction * kRadius;
}

bool AbilityFx::insideBarrier(const nu::Vec3& p) const {
    return barrier_.state == Barrier::State::Up && glm::length(p - barrier_.centre) < kRadius;
}

void AbilityFx::strikeBarrier(const nu::Vec3& from) {
    nu::Vec3 to = from - barrier_.centre;
    to = glm::dot(to, to) > 1.0e-4f ? glm::normalize(to) : kUp;
    to.y = std::max(to.y, (barrier_.floor + 0.35f - barrier_.centre.y) / kRadius); // a low blow shows above the ground
    const nu::Vec3 n = glm::normalize(to);
    Barrier::Hit& hit = barrier_.hits[barrier_.hits[0].age > barrier_.hits[1].age ? 0 : 1]; // over the older one
    hit = {n, 0.0f};
    const nu::Vec3 at = onBarrier(n);
    for (int i = 0; i < 26; ++i) { // it spatters off the glass, along it more than away
        const nu::Vec3 d = anywhere();
        Spark s;
        s.position = at;
        s.velocity = (d - n * (0.8f * glm::dot(d, n))) * (2.0f + 6.0f * unit()) + n * (1.0f + 2.5f * unit());
        s.lifetime = 0.18f + 0.45f * unit() * unit();
        s.size = 0.005f + 0.008f * unit() * unit();
        s.floor = barrier_.floor;
        addSpark(s);
    }
    for (int i = 0; i < 4; ++i) {
        const nu::Vec3 d = anywhere();
        Flame f;
        f.position = at + d * 0.06f;
        f.velocity = (d - n * glm::dot(d, n)) * (2.5f + 2.0f * unit()) + n * 0.8f;
        f.axis = glm::normalize(d + n * 0.4f + kUp * 0.4f);
        f.lifetime = 0.14f + 0.12f * unit();
        f.size = 0.13f + 0.08f * unit();
        f.drag = 8.0f;
        addFlame(f);
    }
}

void AbilityFx::dropBarrier(bool broken, bool nova) {
    if (barrier_.state != Barrier::State::Up) {
        return;
    }
    barrier_.state = broken || nova ? Barrier::State::Bursting : Barrier::State::Dissolving;
    barrier_.ending = 0.0f;
    if (barrier_.state == Barrier::State::Dissolving) {
        return;
    }
    // Its plates fly apart and cool; the glass between them goes up in sparks.
    const float force = nova ? 1.7f : 1.0f;
    for (int i = 0; i < (nova ? 64 : 46); ++i) {
        const nu::Vec3 d = anywhere();
        const nu::Vec3 at = onBarrier(d);
        if (at.y < barrier_.floor + 0.05f) {
            continue;
        }
        Chunk c;
        c.position = at;
        c.velocity = d * ((2.4f + 3.8f * unit()) * force) + kUp * (0.8f + 1.8f * unit()) + anywhere() * 0.8f;
        c.axis = anywhere();
        c.angle = 6.2831853f * unit();
        c.spin = 5.0f + 11.0f * unit();
        c.shape = {1.0f, 0.8f, 0.45f + 0.5f * unit()};
        c.splinter = true;
        c.heat = 0.55f + 0.4f * unit();
        c.lifetime = 0.7f + 0.8f * unit();
        c.cooling = 0.65f * c.lifetime;
        c.size = 0.05f + 0.15f * unit() * unit();
        c.floor = barrier_.floor;
        addChunk(c);
    }
    for (int i = 0; i < (nova ? 220 : 120); ++i) {
        const nu::Vec3 d = anywhere();
        Spark s;
        s.position = onBarrier(d);
        s.velocity = d * ((1.5f + 7.0f * unit() * unit()) * force) + anywhere() * 1.5f + kUp * 0.8f;
        s.lifetime = 0.30f + 0.80f * unit() * unit();
        s.size = 0.004f + 0.009f * unit() * unit();
        s.floor = barrier_.floor;
        addSpark(s);
    }
    if (!nova) {
        return;
    }
    const nu::Vec3 feet{barrier_.centre.x, barrier_.floor, barrier_.centre.z};
    for (int i = 0; i < 110; ++i) { // Barrier Nova: a low wave of fire rolls out over the ground, torn, with a trailing back
        const float a = 6.2831853f * (static_cast<float>(i) + 2.0f * unit()) / 110.0f;
        const nu::Vec3 d{std::cos(a), 0.0f, std::sin(a)};
        const float lead = 1.0f - unit() * unit(); // most of it is in the front
        Flame f;
        f.position = feet + d * (1.0f + 0.4f * unit()) + kUp * (0.08f + 0.16f * unit());
        f.velocity = d * (6.0f + 10.0f * lead) + kUp * (0.3f + 0.9f * unit());
        f.axis = glm::normalize(d + kUp * (0.35f + 0.8f * unit()) + anywhere() * 0.35f);
        f.lifetime = 0.22f + 0.30f * unit();
        f.size = 0.16f + 0.28f * unit() * unit();
        f.stretch = 1.1f + 0.8f * unit();
        f.drag = 3.4f;
        f.rise = 2.0f;
        f.brightness = 0.65f + 0.45f * lead;
        addFlame(f);
    }
    scorch(feet, 1.5f, 2.2f);
}

void AbilityFx::updateBarrier(const nu::Vec3& centre, float floor, float health, std::span<const nu::Vec3> fists, float dt) {
    Barrier& b = barrier_;
    if (b.state == Barrier::State::None) {
        return;
    }
    b.centre = centre + kUp * kLift;
    b.floor = floor;
    b.health = b.state == Barrier::State::Up ? health : b.health;
    const float before = b.age;
    b.age += dt;
    for (Barrier::Hit& hit : b.hits) {
        hit.age += dt;
    }
    if (before < kClash && b.age >= kClash && fists.size() >= 2) { // forearm on forearm
        const nu::Vec3 at = (fists[0] + fists[1]) * 0.5f;
        for (int i = 0; i < 44; ++i) {
            Spark s;
            s.position = at;
            s.velocity = anywhere() * (2.5f + 6.0f * unit()) + kUp * 1.2f;
            s.lifetime = 0.18f + 0.4f * unit() * unit();
            s.size = 0.005f + 0.009f * unit() * unit();
            s.floor = floor;
            addSpark(s);
        }
    }
    const auto embers = [&](float rate, float height, float ragged, float quick) { // off the burning edge
        const float bottom = floor;
        const float top = b.centre.y + kRadius;
        for (float due = rate * dt; due > 0.0f && unit() < due; due -= 1.0f) {
            const float y = std::clamp(glm::mix(bottom, top, height + ragged * spread()), bottom, top - 0.02f);
            const float up = std::clamp((y - b.centre.y) / kRadius, -1.0f, 1.0f);
            const float a = 6.2831853f * unit();
            const float flat = std::sqrt(1.0f - up * up);
            const nu::Vec3 d{flat * std::cos(a), up, flat * std::sin(a)};
            Spark s;
            s.position = onBarrier(d);
            s.velocity = d * (0.2f + 0.5f * unit()) + kUp * (quick * (0.4f + unit())) + anywhere() * 0.4f;
            s.lifetime = 0.35f + 0.8f * unit() * unit();
            s.size = 0.004f + 0.006f * unit() * unit();
            s.floor = floor;
            addSpark(s);
        }
    };
    const float raise = (b.age - kClash) / kRaise;
    if (raise > 0.0f && raise < 1.0f) {
        embers(260.0f, raise, 0.12f, 1.6f);
    }
    if (b.state == Barrier::State::Up) {
        return;
    }
    b.ending += dt;
    if (b.state == Barrier::State::Dissolving) {
        const float t = b.ending / kDissolve;
        embers(230.0f * (1.0f - 0.6f * t), 1.0f - t, 0.30f, 0.9f); // it goes from the crown down
    }
    if (b.ending >= (b.state == Barrier::State::Dissolving ? kDissolve : kBurst)) {
        b.state = Barrier::State::None;
    }
}

void AbilityFx::appendBarrier(const SpriteView& view, const nu::Vec3& centre, float back, std::vector<nu::DrawItem>& out,
                              std::vector<nu::PointLight>& lights) const {
    const Barrier& b = barrier_;
    const float age = b.age - back;
    if (b.state == Barrier::State::None || age <= kClash) {
        return;
    }
    const nu::Vec3 middle = centre + kUp * kLift;
    const float raise = std::clamp((age - kClash) / kRaise, 0.0f, 1.0f);
    const float ending = b.state == Barrier::State::Up ? 0.0f : std::max(0.0f, b.ending - back);
    const float dissolve = b.state == Barrier::State::Dissolving ? std::clamp(ending / kDissolve, 0.0f, 1.0f) : 0.0f;
    const float burst = b.state == Barrier::State::Bursting ? std::clamp(ending / kBurst, 0.0f, 1.0f) : 0.0f;
    // It is flung open past its size and settles; bursting, it swells.
    const float open = 1.0f - std::exp(-9.0f * (age - kClash)) * std::cos(11.0f * (age - kClash)) * 0.45f;
    const float radius = kRadius * open * (1.0f + 0.22f * burst);

    const nu::Vec3 to = view.eye() - middle;
    const float away = glm::length(to);
    const nu::Vec3 z = away > 1.0e-3f ? to / away : nu::Vec3{0.0f, 0.0f, 1.0f};
    nu::Vec3 x = glm::cross(kUp, z);
    x = glm::length(x) > 1.0e-3f ? glm::normalize(x) : nu::Vec3{1.0f, 0.0f, 0.0f};
    const nu::Vec3 y = glm::cross(z, x);
    for (size_t i = 0; i < shells_.size(); ++i) {
        const float side = i == 0 ? -1.0f : 1.0f;
        nu::DrawItem d;
        d.mesh = &shells_[i];
        d.transform = nu::Mat4{nu::Vec4{x * radius, 0.0f}, nu::Vec4{y * radius, 0.0f}, nu::Vec4{z * radius, 0.0f},
                               nu::Vec4{middle + z * (radius * side), 1.0f}};
        d.material.baseColor = {raise, dissolve, burst, b.seed};
        d.material.metallic = b.floor;
        d.material.roughness = b.health;
        const auto hit = [&](const Barrier::Hit& h) { return nu::Vec4{h.direction, std::max(0.0f, h.age - back) / kRipple}; };
        d.material.emissive = hit(b.hits[0]);
        d.material.rim = hit(b.hits[1]);
        d.material.mapFlags = nu::kMapBarrier;
        d.blend = nu::BlendMode::Alpha;
        d.castShadow = false;
        out.push_back(d);
    }
    const float left = (1.0f - dissolve) * (1.0f - burst);
    float struck = 0.0f;
    for (const Barrier::Hit& h : b.hits) {
        struck = std::max(struck, std::exp(-6.0f * h.age));
    }
    const float flash = std::exp(-7.0f * (age - kClash)) + (b.state == Barrier::State::Bursting ? 2.0f * std::exp(-9.0f * ending) : 0.0f);
    lights.push_back({nu::Vec3{middle.x, b.floor + 0.45f, middle.z}, 4.2f, {1.0f, 0.36f, 0.07f}, (1.3f * raise + 2.5f * struck) * left + 6.0f * flash});
}

} // namespace nine
