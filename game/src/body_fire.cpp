#include "body_fire.hpp"

#include "game_math.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

constexpr size_t kMaxDrops = 110;

// Size of the flame at each of PlayerAnimator's vents (m): shoulders, upper back, forearms, claws.
constexpr std::array<float, PlayerAnimator::kVentCount> kFlameSize{0.40f, 0.40f, 0.44f, 0.36f, 0.36f, 0.24f, 0.24f, 0.15f, 0.15f};
constexpr size_t kClaws = 7; ///< The first of the two claw vents.

} // namespace

void BodyFire::reset() {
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

void BodyFire::update(float dt, const PlayerAnimator& body, float heat, float ground) {
    if (!body.ready() || dt <= 0.0f) {
        return;
    }
    std::uniform_real_distribution<float> u(0.0f, 1.0f);
    const auto spread = [&](float r) { return nu::Vec3{u(rng_) - 0.5f, u(rng_) - 0.5f, u(rng_) - 0.5f} * (2.0f * r); };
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
    heat_ += (heat - heat_) * (1.0f - std::exp(-6.0f * dt));
    const float phase = body.actionPhase(PlayerAction::Reload);
    const float hands = std::max(body.castFlash(), phase > 0.0f && phase < 0.8f ? std::min(phase * 3.0f, (0.8f - phase) * 4.0f) : 0.0f);
    hands_ += (hands - hands_) * (1.0f - std::exp(-14.0f * dt));

    for (size_t i = 0; i < vents_.size(); ++i) {
        const bool claw = i >= kClaws;
        const float speed = glm::length(drift_[i]);
        // Embers: shaken loose by movement.
        if (u(rng_) < dt * heat_ * (claw ? 1.2f + 14.0f * hands_ : 2.0f + 0.35f * speed)) {
            Drop d;
            d.position = vents_[i] + spread(0.10f);
            d.velocity = drift_[i] * 0.25f + spread(0.35f) + nu::Vec3{0.0f, 0.9f + 0.9f * u(rng_), 0.0f};
            d.lifetime = 0.7f + 0.9f * u(rng_);
            d.size = 0.016f + 0.018f * u(rng_);
            add(d);
        }
        // Melt: slow drops off the claws and forearms, flung by a swing.
        if (i >= kClaws - 2 && u(rng_) < dt * std::min(heat_, 1.6f) * (0.8f + 0.12f * speed + 5.0f * hands_)) {
            Drop d;
            d.melt = true;
            d.position = vents_[i] + spread(0.05f);
            d.velocity = drift_[i] * 0.45f + spread(0.2f);
            d.lifetime = 4.0f;
            d.size = 0.030f + 0.030f * u(rng_);
            add(d);
        }
    }

    for (Drop& d : drops_) {
        d.age += dt;
        if (d.landed) {
            continue;
        }
        if (d.melt) {
            d.velocity.y -= 11.0f * dt;
        } else {
            d.velocity *= 1.0f - std::min(1.0f, 1.6f * dt);
            d.velocity.y += 0.9f * dt;
            d.velocity.x += std::sin(d.age * 9.0f + d.size * 400.0f) * 1.4f * dt;
        }
        d.position += d.velocity * dt;
        if (d.melt && d.position.y <= ground_ + 0.02f && d.position.y > ground_ - 1.0f) {
            d.position.y = ground_ + 0.02f;
            d.landed = true;
            d.age = 0.0f;
            d.lifetime = 0.8f + 0.9f * u(rng_);
        }
    }
    std::erase_if(drops_, [](const Drop& d) { return d.age >= d.lifetime; });
}

void BodyFire::splash(const nu::Vec3& at, int count) {
    std::uniform_real_distribution<float> u(0.0f, 1.0f);
    for (int i = 0; i < count; ++i) {
        const float a = 6.2831853f * u(rng_);
        const float out = 1.2f + 2.6f * u(rng_);
        Drop d;
        d.melt = true;
        d.position = {at.x, std::max(at.y, ground_ + 0.1f), at.z};
        d.velocity = {std::cos(a) * out, 2.0f + 3.2f * u(rng_), std::sin(a) * out};
        d.lifetime = 4.0f;
        d.size = 0.045f + 0.045f * u(rng_);
        add(d);
    }
}

void BodyFire::appendDraws(const SpriteView& view, float alpha, std::vector<nu::DrawItem>& out) const {
    const float back = (1.0f - alpha) * lastDt_;
    for (size_t i = 0; i < vents_.size(); ++i) {
        const nu::Vec3 vent = jumped(heldVents_[i], vents_[i]) ? vents_[i] : glm::mix(heldVents_[i], vents_[i], alpha);
        const float boost = i >= kClaws ? 0.55f + 2.2f * hands_ : 0.62f + 0.38f * heat_;
        const float size = kFlameSize[i] * std::min(boost, 2.2f) * std::min(1.0f, heat_ * 1.3f);
        if (size > 0.03f) {
            // Ragged tongues licking out of each crack, blown back by his own movement.
            const nu::Vec3 blown = nu::Vec3{0.0f, 1.0f, 0.0f} - drift_[i] * nu::Vec3{0.24f, 0.08f, 0.24f};
            for (int k = 0; k < 4; ++k) {
                const float id = static_cast<float>(i) * 11.3f + static_cast<float>(k) * 37.0f;
                const float lick = 0.62f + 0.38f * std::sin(time_ * (3.1f + 0.7f * static_cast<float>(k)) + id);
                const float s = size * lick * (k == 0 ? 1.0f : 0.75f);
                const nu::Vec3 out3{std::sin(id * 1.7f), 0.0f, std::cos(id * 2.3f)};
                const nu::Vec3 lean = glm::normalize(blown + out3 * 0.45f);
                const nu::Vec3 at = vent + out3 * (size * 0.34f) + lean * (s * 0.35f);
                // His shoulder is right under the crosshair: flames there would hide what he aims at.
                const float clear = view.aimClearance(at - lean * (s * 0.8f), at + lean * (s * 0.8f));
                if (clear > 0.02f) {
                    appendTongue(view, at, lean, s * 1.25f, s * 1.75f, nu::Vec3{0.50f, 0.27f, 0.13f} * clear, id, out);
                }
            }
        }
    }
    for (const Drop& d : drops_) {
        const float left = 1.0f - d.age / d.lifetime;
        if (d.landed) {
            appendPool(view, d.position, d.size * 2.4f, nu::Vec3{1.5f, 0.24f, 0.02f} * (left * left), out);
        } else {
            const nu::Vec3 color = d.melt ? nu::Vec3{3.4f, 0.80f, 0.07f} : nu::Vec3{3.0f, 0.70f, 0.07f} * std::min(1.0f, left * 1.6f);
            appendStreak(view, d.position - d.velocity * back, d.velocity * 0.022f, d.size, color, out);
        }
    }
}

} // namespace nine
