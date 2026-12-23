#include "body_fire.hpp"

#include "game_math.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace nine {
namespace {

constexpr size_t kMaxDrops = 160;
constexpr size_t kMaxPuffs = 380;
constexpr size_t kMaxEmbers = 420;

// Size of the flame at each of PlayerAnimator's vents (m): shoulders, upper back, forearms, claws.
constexpr std::array<float, PlayerAnimator::kVentCount> kFlameSize{0.25f, 0.25f, 0.28f, 0.23f, 0.23f, 0.16f, 0.16f, 0.11f, 0.11f};
constexpr size_t kClaws = 7; ///< The first of the two claw vents.

/// The air he stirs up: slow eddies that carry gas and embers alike, so neighbours drift together.
nu::Vec3 eddy(const nu::Vec3& p, float t) {
    return {std::sin(p.y * 2.9f + t * 1.7f) + 0.6f * std::sin(p.z * 5.3f - t * 2.9f + p.y * 3.1f),
            0.7f * std::sin(p.x * 3.3f + t * 2.1f) + 0.4f * std::sin(p.z * 4.7f + t * 3.3f),
            std::sin(p.x * 3.1f - t * 1.9f) + 0.6f * std::sin(p.y * 5.9f + t * 2.3f + p.x * 2.7f)};
}

/// What a glowing cinder looks like as it cools, `heat` 1..0: yellow-white, orange, then a dull red.
nu::Vec3 glowOf(float heat) {
    const float h = std::clamp(heat, 0.0f, 1.0f);
    return nu::Vec3{1.0f, 0.045f + 0.50f * h * h, 0.004f + 0.16f * h * h * h * h} * (0.12f + 17.5f * h * h * h);
}

} // namespace

void BodyFire::reset() {
    puffs_.clear();
    embers_.clear();
    drops_.clear();
    settled_ = false;
}

void BodyFire::hold() {
    heldVents_ = vents_;
    lastDt_ = 0.0f;
}

void BodyFire::add(const Drop& drop) {
    if (drops_.size() < kMaxDrops) {
        drops_.push_back(drop);
    }
}

void BodyFire::update(float dt, const PlayerAnimator& body, float heat, float ground, float fury) {
    if (!body.ready() || dt <= 0.0f) {
        return;
    }
    const auto before = settled_ ? vents_ : body.vents();
    const auto at = body.vents();
    const float ease = 1.0f - std::exp(-9.0f * dt);
    for (size_t i = 0; i < at.size(); ++i) {
        nu::Vec3 v = settled_ ? (at[i] - vents_[i]) / dt : nu::Vec3{0.0f};
        if (glm::length(v) > 40.0f) {
            v = nu::Vec3{0.0f}; // teleported
        }
        drift_[i] += (v - drift_[i]) * ease;
        vents_[i] = at[i];
    }
    settled_ = true;
    lastDt_ = dt;
    time_ += dt;
    ground_ = ground;
    fury_ = fury;
    heat_ += (heat - heat_) * (1.0f - std::exp(-6.0f * dt));
    const float phase = body.actionPhase(PlayerAction::Reload);
    const float hands = std::max(body.castFlash(), phase > 0.0f && phase < 0.8f ? std::min(phase * 3.0f, (0.8f - phase) * 4.0f) : 0.0f);
    hands_ += (hands - hands_) * (1.0f - std::exp(-14.0f * dt));

    for (Puff& p : puffs_) {
        p.age += dt;
        p.velocity *= std::exp(-4.0f * dt); // the air drags it off him ...
        p.velocity.y += 6.0f * dt;          // ... and it is hot
        p.position += (p.velocity + eddy(p.position * 1.8f, time_ * 1.6f) * 0.16f) * dt;
    }
    std::erase_if(puffs_, [](const Puff& p) { return p.age >= p.lifetime; });

    for (Ember& e : embers_) {
        e.age += dt;
        const float life = e.age / e.lifetime;
        e.velocity *= std::exp(-1.9f * dt);
        e.velocity.y += (2.1f - 2.9f * life) * dt; // carried up while it is hot, sinking as it dies
        e.velocity += eddy(e.position * 1.3f + nu::Vec3{e.phase * 0.08f}, time_) * (3.4f * dt);
        e.position += e.velocity * dt;
        if (e.position.y < ground_ + 0.01f && e.position.y > ground_ - 1.0f) {
            e.position.y = ground_ + 0.01f; // glows on where it settles
            e.velocity = nu::Vec3{0.0f};
        }
    }
    std::erase_if(embers_, [](const Ember& e) { return e.age >= e.lifetime; });

    std::uniform_real_distribution<float> u(0.0f, 1.0f);
    for (Drop& d : drops_) {
        d.age += dt;
        if (d.landed) {
            continue;
        }
        d.velocity.y -= 11.0f * dt;
        d.position += d.velocity * dt;
        if (d.position.y <= ground_ + 0.02f && d.position.y > ground_ - 1.0f) {
            d.position.y = ground_ + 0.02f;
            d.landed = true;
            d.age = 0.0f;
            d.lifetime = 0.8f + 0.9f * u(rng_);
        }
    }
    std::erase_if(drops_, [](const Drop& d) { return d.age >= d.lifetime; });

    spawn(dt, before);
    rage(dt, body);
}

void BodyFire::rage(float dt, const PlayerAnimator& body) {
    const auto at = body.bodyPoints();
    const auto was = std::exchange(body_, at);
    if (fury_ < 0.05f) {
        return;
    }
    std::uniform_real_distribution<float> u(0.0f, 1.0f);
    for (size_t i = 0; i < at.size(); ++i) {
        const nu::Vec3 moved = jumped(was[i], at[i]) ? nu::Vec3{0.0f} : (at[i] - was[i]) / dt;
        const nu::Vec3 from = jumped(was[i], at[i]) ? at[i] : was[i];
        const float a = 6.2831853f * u(rng_);
        const nu::Vec3 out{std::cos(a), 0.4f * (u(rng_) - 0.5f), std::sin(a)};
        if (u(rng_) < dt * fury_ * 8.0f && puffs_.size() < kMaxPuffs) { // fire breaks out of the rock everywhere
            Puff p;
            p.position = glm::mix(from, at[i], u(rng_)) + out * 0.17f;
            p.velocity = moved * 0.45f + out * (0.5f + 1.1f * u(rng_)) + nu::Vec3{0.0f, 0.8f + 1.2f * u(rng_), 0.0f};
            p.axis = glm::normalize(p.velocity - moved + nu::Vec3{0.0f, 1.2f, 0.0f});
            p.stretch = 1.5f + 0.8f * u(rng_);
            p.lifetime = 0.28f + 0.34f * u(rng_);
            p.size = (0.13f + 0.13f * u(rng_)) * (0.6f + 0.4f * fury_);
            p.seed = 61.0f * u(rng_);
            puffs_.push_back(p);
        }
        if (u(rng_) < dt * fury_ * 4.0f) { // melt running off him
            Drop d;
            d.position = at[i] + out * 0.18f;
            d.velocity = moved * 0.5f + out * (0.3f + 1.5f * u(rng_) * u(rng_)) + nu::Vec3{0.0f, 1.2f * u(rng_), 0.0f};
            d.size = 0.008f + 0.012f * u(rng_) * u(rng_);
            add(d);
        }
    }
}

void BodyFire::spawn(float dt, const std::array<nu::Vec3, PlayerAnimator::kVentCount>& before) {
    std::uniform_real_distribution<float> u(0.0f, 1.0f);
    const auto spread = [&](float r) { return nu::Vec3{u(rng_) - 0.5f, u(rng_) - 0.5f, u(rng_) - 0.5f} * (2.0f * r); };
    // How many of something that comes `rate` times a second come in this tick.
    const auto due = [&](float rate) {
        const float n = rate * dt;
        return static_cast<int>(n) + (u(rng_) < n - std::floor(n) ? 1 : 0);
    };
    const float lit = std::min(1.0f, heat_ * 1.3f);
    for (size_t i = 0; i < vents_.size(); ++i) {
        const bool claw = i >= kClaws;
        const float speed = glm::length(drift_[i]);
        const nu::Vec3 from = jumped(before[i], vents_[i]) ? vents_[i] : before[i];
        const auto somewhere = [&] { return glm::mix(from, vents_[i], u(rng_)); }; // along this tick's path: no clumps

        const float boost = claw ? 2.4f * hands_ : 0.70f + 0.30f * heat_ + 0.45f * fury_; // his claws only burn while he works the fire
        const float size = kFlameSize[i] * std::min(claw ? std::max(boost, 1.2f * fury_) : boost, 2.2f) * lit;
        if (size > 0.07f) { // any smaller and it is a spark, not a flame
            for (int k = due(18.0f + 5.0f * speed); k > 0 && puffs_.size() < kMaxPuffs; --k) {
                Puff p;
                p.position = somewhere() + spread(kFlameSize[i] * 0.42f);
                p.velocity = drift_[i] * 0.50f + spread(0.25f) + nu::Vec3{0.0f, 0.55f + 0.5f * u(rng_), 0.0f};
                // Which way the flame lies: up when he stands, streaming out behind him when he runs.
                const nu::Vec3 away = p.velocity - drift_[i] + nu::Vec3{0.0f, 1.1f, 0.0f};
                p.axis = glm::normalize(away + spread(0.35f));
                p.stretch = 1.25f + 0.16f * std::min(glm::length(away), 5.0f) + 0.5f * u(rng_);
                p.lifetime = (0.24f + 0.34f * u(rng_) * u(rng_) + 0.10f * u(rng_)) / (1.0f + 0.10f * speed); // the wind tears it out
                p.size = size * (0.55f + 0.75f * u(rng_)) / (1.0f + 0.045f * speed);
                p.seed = 61.0f * u(rng_);
                puffs_.push_back(p);
            }
        }
        // Embers: his skin scorching off him. Always a few; movement tears more loose.
        for (int k = due(heat_ * (claw ? 1.5f + 26.0f * hands_ : 4.0f + 1.7f * speed)); k > 0 && embers_.size() < kMaxEmbers; --k) {
            Ember e;
            e.position = somewhere() + spread(0.13f);
            const float kick = u(rng_) * u(rng_); // now and then one is spat out
            e.velocity = drift_[i] * (0.20f + 0.35f * u(rng_)) + spread(0.45f + 1.8f * kick) + nu::Vec3{0.0f, 0.5f + 1.5f * u(rng_), 0.0f};
            e.lifetime = 0.45f + 1.9f * u(rng_) * u(rng_) + 0.5f * u(rng_);
            const float grain = u(rng_);
            e.size = 0.0030f + 0.0055f * grain * grain * grain; // dust, mostly
            e.phase = 40.0f * u(rng_);
            embers_.push_back(e);
        }
        // Melt: slow drops off the claws and forearms, flung by a swing.
        if (i >= kClaws - 2 && u(rng_) < dt * std::min(heat_, 1.6f) * (0.8f + 0.12f * speed + 5.0f * hands_)) {
            Drop d;
            d.position = vents_[i] + spread(0.05f);
            d.velocity = drift_[i] * 0.45f + spread(0.2f);
            d.size = 0.004f + 0.005f * u(rng_);
            add(d);
        }
    }
}

void BodyFire::splash(const nu::Vec3& at, int count) {
    std::uniform_real_distribution<float> u(0.0f, 1.0f);
    for (int i = 0; i < count; ++i) {
        const float a = 6.2831853f * u(rng_);
        const float out = 1.2f + 2.6f * u(rng_);
        Drop d;
        d.position = {at.x, std::max(at.y, ground_ + 0.1f), at.z};
        d.velocity = {std::cos(a) * out, 2.0f + 3.2f * u(rng_), std::sin(a) * out};
        d.size = 0.007f + 0.011f * u(rng_);
        add(d);
    }
}

void BodyFire::appendDraws(const SpriteView& view, float alpha, std::vector<nu::DrawItem>& out) const {
    constexpr float kShutter = 0.018f; // s: how long a moving speck smears
    const float back = (1.0f - alpha) * lastDt_;
    for (const Puff& p : puffs_) {
        const float age = std::clamp((p.age - back) / p.lifetime, 0.0f, 1.0f);
        const nu::Vec3 at = p.position - p.velocity * back;
        const float size = p.size * (0.55f + 0.75f * std::sqrt(age)); // it spreads as it burns out
        const float height = size * p.stretch * 1.7f;
        const float lens = glm::smoothstep(1.4f, 3.4f, glm::length(at - view.eye())); // the finisher's camera comes close
        if (lens < 0.02f) {
            continue;
        }
        const float fade = lens * std::min(age * 7.0f, 1.0f);
        appendFire(view, at, p.axis, size * 1.5f, height, 1.0f, 0.80f * fade, age, p.seed, out);
    }
    for (const Ember& e : embers_) {
        const float life = e.age / e.lifetime;
        // It breathes with the air rushing past it, and gutters before it goes out.
        const float breath = 0.72f + 0.28f * std::sin(time_ * 17.0f + e.phase) * std::sin(time_ * 29.0f + e.phase * 2.3f);
        const float heat = (1.0f - 0.85f * life) * breath;
        appendSpark(view, e.position - e.velocity * back, e.velocity * kShutter, e.size,
                    glowOf(heat) * std::min(1.0f, (1.0f - life) * 5.0f), out);
    }
    for (const Drop& d : drops_) {
        const float left = 1.0f - d.age / d.lifetime;
        if (d.landed) {
            appendPool(view, d.position, d.size * 6.0f, nu::Vec3{2.2f, 0.34f, 0.025f} * (left * left), out);
        } else {
            appendSpark(view, d.position - d.velocity * back, d.velocity * (kShutter * 1.3f), d.size, nu::Vec3{11.0f, 2.8f, 0.35f}, out);
        }
    }
}

} // namespace nine
