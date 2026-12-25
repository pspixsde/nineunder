#include "impact_fx.hpp"

#include "procgen.hpp"

#include <algorithm>
#include <cmath>

namespace nine {

using procgen::range;

namespace {

constexpr float kGravity = 17.0f;
constexpr nu::Vec3 kUp{0.0f, 1.0f, 0.0f};
constexpr float kDrag = 5.5f;  ///< 1/s: how soon the air stops the dust.
constexpr int kClumps = 3;     ///< To a cloud.
constexpr size_t kMaxDust = 160;
constexpr size_t kMaxGrit = 400;
constexpr size_t kMaxChips = 72;

/// Lit as the ground it came off is, from wherever it is seen: a card's own face would go dark on one side of the sun.
nu::DrawItem asGround(nu::DrawItem d) {
    d.transform[2] = nu::Vec4{kUp, 0.0f};
    d.material.mapFlags = nu::kMapSoftSprite;
    d.material.roughness = 1.0f;
    d.blend = nu::BlendMode::Alpha;
    return d;
}

template <typename T> void age(std::vector<T>& all, float dt) {
    for (T& p : all) {
        p.age += dt;
    }
    std::erase_if(all, [](const T& p) { return p.age >= p.lifetime; });
}

template <typename T> void add(std::vector<T>& all, const T& one, size_t most) {
    if (all.size() < most) {
        all.push_back(one);
    }
}

} // namespace

void ImpactFx::reset() {
    dust_.clear();
    grit_.clear();
    chips_.clear();
}

void ImpactFx::slam(const nu::Vec3& head, const nu::Vec3& foot, float halfWidth, const Terrain& terrain) {
    const nu::Vec3 flat{foot.x - head.x, 0.0f, foot.z - head.z};
    const float length = std::max(glm::length(flat), 0.01f);
    const nu::Vec3 dir = flat / length;
    const nu::Vec3 side{dir.z, 0.0f, -dir.x};
    const auto ground = [&](nu::Vec3 p, float over) {
        p.y = terrain.surfaceHeight(p) + over;
        return p;
    };

    // The air under it has to go somewhere: a low wall of dust shoots out along both sides and off the far end.
    constexpr int kAlong = 9;
    for (int k = 0; k < kAlong; ++k) {
        for (const float s : {-1.0f, 1.0f}) {
            const float along = length * (static_cast<float>(k) + 0.5f + 0.4f * spread()) / static_cast<float>(kAlong);
            const float hard = 0.6f + 0.4f * along / length; // the far end comes down hardest
            Dust d;
            d.position = ground(head + dir * along + side * (s * halfWidth * (0.6f + 0.5f * unit())), 0.16f);
            d.velocity = (side * s + dir * (0.30f * spread())) * ((4.5f + 5.5f * unit()) * hard) + kUp * (0.4f + 1.0f * unit());
            d.lifetime = 0.75f + 0.65f * unit();
            d.from = 0.55f + 0.25f * unit();
            d.to = 1.7f + 0.9f * unit();
            d.tall = 0.45f + 0.25f * unit();
            d.density = 0.95f;
            d.seed = 61.0f * unit();
            add(dust_, d, kMaxDust);
        }
    }
    for (int k = 0; k < 7; ++k) { // off the far end, in a fan
        const float a = 1.2f * spread();
        const nu::Vec3 out = dir * std::cos(a) + side * std::sin(a);
        Dust d;
        d.position = ground(foot + out * 0.1f, 0.18f);
        d.velocity = out * (4.5f + 5.5f * unit()) + kUp * (0.3f + 0.6f * unit());
        d.lifetime = 0.8f + 0.6f * unit();
        d.from = 0.6f + 0.25f * unit();
        d.to = 1.9f + 0.9f * unit();
        d.tall = 0.5f + 0.25f * unit();
        d.density = 0.95f;
        d.seed = 61.0f * unit();
        add(dust_, d, kMaxDust);
    }
    for (int k = 0; k < 9; ++k) { // what it beats up hangs over it, and drifts off last
        Dust d;
        d.position = ground(head + dir * (length * unit()) + side * (halfWidth * spread()), 0.30f);
        d.velocity = side * (0.7f * spread()) + dir * (0.5f * spread()) + kUp * (2.2f + 2.8f * unit());
        d.lifetime = 1.3f + 1.0f * unit();
        d.from = 0.6f + 0.3f * unit();
        d.to = 1.9f + 0.8f * unit();
        d.tall = 0.95f;
        d.density = 0.60f;
        d.seed = 61.0f * unit();
        add(dust_, d, kMaxDust);
    }

    // Round the edge of what it covers, thrown up and out.
    const auto edge = [&](float over, nu::Vec3& out) {
        const float along = length * std::sqrt(unit());
        const float s = unit() < 0.5f ? -1.0f : 1.0f;
        const bool end = unit() < 0.25f;
        out = end ? glm::normalize(dir + side * (0.9f * spread())) : glm::normalize(side * s + dir * (0.7f * spread()));
        return ground(end ? foot + side * (halfWidth * spread()) : head + dir * along + side * (s * halfWidth), over);
    };
    for (int k = 0; k < 120; ++k) {
        Grit g;
        nu::Vec3 out;
        g.position = edge(0.05f, out);
        g.floor = g.position.y - 0.04f;
        const float quick = unit();
        g.velocity = out * (1.0f + 4.2f * quick) + kUp * (1.4f + 4.6f * unit() * unit());
        g.lifetime = 0.50f + 0.60f * unit();
        g.shade = 0.10f + 0.34f * unit() * unit();
        g.size = 0.024f + 0.050f * unit() * unit();
        add(grit_, g, kMaxGrit);
    }
    for (int k = 0; k < 24; ++k) {
        Chip c;
        nu::Vec3 out;
        c.position = edge(0.08f, out);
        c.floor = c.position.y - 0.08f;
        c.velocity = out * (0.9f + 2.9f * unit()) + kUp * (1.8f + 3.6f * unit());
        c.axis = glm::normalize(nu::Vec3{spread(), spread(), spread()} + kUp * 0.01f);
        c.shape = {0.7f + 0.6f * unit(), 0.35f + 0.5f * unit(), 0.7f + 0.6f * unit()};
        c.angle = 6.28f * unit();
        c.spin = 8.0f + 14.0f * unit();
        c.lifetime = 1.1f + 1.1f * unit();
        c.size = 0.035f + 0.090f * unit() * unit();
        c.rock = static_cast<int>(97.0f * unit());
        add(chips_, c, kMaxChips);
    }
}

void ImpactFx::update(float dt) {
    age(dust_, dt);
    age(grit_, dt);
    age(chips_, dt);
    for (Dust& d : dust_) {
        d.velocity *= std::exp(-kDrag * dt); // it shoots out, and then it only hangs
        d.position += d.velocity * dt;
    }
    for (Grit& g : grit_) {
        g.velocity.y -= kGravity * dt;
        g.position += g.velocity * dt;
        if (g.position.y < g.floor && g.velocity.y < 0.0f) {
            g.position.y = g.floor;
            g.velocity = {0.35f * g.velocity.x, -0.22f * g.velocity.y, 0.35f * g.velocity.z};
        }
    }
    for (Chip& c : chips_) {
        c.velocity.y -= kGravity * dt;
        c.position += c.velocity * dt;
        c.angle += c.spin * dt;
        const float rest = c.floor + 0.3f * c.size;
        if (c.position.y < rest && c.velocity.y < 0.0f) {
            c.position.y = rest;
            c.velocity = {0.5f * c.velocity.x, c.velocity.y < -1.2f ? -0.32f * c.velocity.y : 0.0f, 0.5f * c.velocity.z};
            c.spin *= 0.45f;
        }
    }
}

void ImpactFx::appendDraws(const SpriteView& view, std::span<const nu::GpuMesh> rocks, float back, std::vector<nu::DrawItem>& out) const {
    if (!rocks.empty()) {
        for (const Chip& c : chips_) {
            const float t = std::clamp((c.age - back) / c.lifetime, 0.0f, 1.0f);
            const nu::Vec3 at = c.position - c.velocity * back;
            if (glm::length(at - view.eye()) < 1.5f) {
                continue; // a stone in the lens would fill the screen
            }
            nu::DrawItem d;
            d.mesh = &rocks[static_cast<size_t>(c.rock) % rocks.size()];
            d.transform = glm::translate(nu::Mat4{1.0f}, at) * glm::rotate(nu::Mat4{1.0f}, c.angle - c.spin * back, c.axis) *
                          glm::scale(nu::Mat4{1.0f}, c.shape * (c.size * std::min(1.0f, (1.0f - t) * 4.0f)));
            d.material.mapFlags = nu::kMapLava; // gone cold: bare basalt
            d.material.roughness = 1.0f;
            d.castShadow = false;
            out.push_back(d);
        }
    }
    for (const Grit& g : grit_) {
        const float t = std::clamp((g.age - back) / g.lifetime, 0.0f, 1.0f);
        const float speed = glm::length(g.velocity);
        nu::DrawItem d = asGround(view.along(g.position - g.velocity * back, g.velocity + kUp * 0.01f, g.size * 1.6f, g.size * (1.6f + 0.35f * speed)));
        d.material.baseColor = {g.shade, 0.88f * g.shade, 0.74f * g.shade, 0.95f * std::min(1.0f, (1.0f - t) * 3.0f)};
        out.push_back(d);
    }
    for (const Dust& p : dust_) {
        const float t = std::clamp((p.age - back) / p.lifetime, 0.0f, 1.0f);
        const float width = glm::mix(p.from, p.to, std::sqrt(t));
        // Thickest the moment it lands: that is the blow.
        const float thick = p.density * std::pow(1.0f - t, 1.3f);
        const nu::Vec3 at = p.position - p.velocity * back + kUp * (0.30f * width * p.tall);
        nu::DrawItem d = view.facing(at, width * 1.5f, width * 1.5f * p.tall);
        d.material.baseColor = {2.15f, 1.85f, 1.50f, thick};
        d.material.emissive = {0.0f, 0.0f, 0.0f, p.seed};
        d.material.mapFlags = nu::kMapMist;
        d.blend = nu::BlendMode::Alpha;
        out.push_back(d);
        // The mist fades out before the lens; the clumps in it do not, and they are what is seen from his shoulder.
        for (int k = 0; k < kClumps; ++k) {
            const int id = static_cast<int>(p.seed * 131.0f) + 17 * k;
            const float size = width * range(id, 701, 0.34f, 0.74f);
            const nu::Vec3 off{range(id, 702, -0.42f, 0.42f), p.tall * range(id, 703, -0.30f, 0.40f), range(id, 704, -0.42f, 0.42f)};
            nu::DrawItem c = asGround(view.facing(at + off * width, size, size * range(id, 705, 0.65f, 0.95f)));
            const float shade = range(id, 706, 0.34f, 0.60f);
            c.material.baseColor = {shade, 0.88f * shade, 0.73f * shade, std::min(0.85f, range(id, 707, 0.45f, 0.95f) * thick)};
            out.push_back(c);
        }
    }
}

} // namespace nine
