#include "ambient_fx.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

constexpr size_t kMaxEmbers = 120;

} // namespace

void AmbientMotes::init(const nu::Vec3& min, const nu::Vec3& max, int ashCount) {
    min_ = min;
    max_ = max;
    motes_.clear();
    motes_.resize(static_cast<size_t>(std::max(0, ashCount)));
    for (Mote& m : motes_) {
        respawnAsh(m, true);
    }
}

void AmbientMotes::respawnAsh(Mote& m, bool anywhere) {
    std::uniform_real_distribution<float> u(0.0f, 1.0f);
    m.ember = false;
    m.position = {min_.x + (max_.x - min_.x) * u(rng_),
                  anywhere ? min_.y + (max_.y - min_.y) * u(rng_) : max_.y,
                  min_.z + (max_.z - min_.z) * u(rng_)};
    // Ash falls slowly and drifts with a faint wind off the Inkin (toward the wall).
    m.velocity = {0.15f * (u(rng_) - 0.5f), -0.18f - 0.25f * u(rng_), -0.25f - 0.2f * u(rng_)};
    m.age = 0.0f;
    m.lifetime = 14.0f + 10.0f * u(rng_);
    m.size = 0.025f + 0.035f * u(rng_);
    m.phase = 6.28f * u(rng_);
}

void AmbientMotes::emitEmbers(const nu::Vec3& origin, float rate, float dt) {
    std::uniform_real_distribution<float> u(0.0f, 1.0f);
    float expected = rate * dt;
    size_t embers = 0;
    for (const Mote& m : motes_) {
        embers += m.ember ? 1u : 0u;
    }
    while (expected > 0.0f && embers < kMaxEmbers) {
        if (expected < 1.0f && u(rng_) > expected) {
            break;
        }
        expected -= 1.0f;
        Mote m;
        m.ember = true;
        m.position = origin + nu::Vec3{0.5f * (u(rng_) - 0.5f), 0.1f * u(rng_), 0.5f * (u(rng_) - 0.5f)};
        m.velocity = {0.4f * (u(rng_) - 0.5f), 1.1f + 1.2f * u(rng_), 0.4f * (u(rng_) - 0.5f)};
        m.lifetime = 1.4f + 1.4f * u(rng_);
        m.size = 0.03f + 0.04f * u(rng_);
        m.phase = 6.28f * u(rng_);
        motes_.push_back(m);
        ++embers;
    }
}

void AmbientMotes::puffAsh(const nu::Vec3& origin, int count) {
    std::uniform_real_distribution<float> u(0.0f, 1.0f);
    for (int i = 0; i < count; ++i) {
        Mote m;
        m.puff = true;
        const float a = 6.2831853f * u(rng_);
        const float r = 0.15f + 0.25f * u(rng_);
        m.position = origin + nu::Vec3{std::cos(a) * r, 0.05f + 0.1f * u(rng_), std::sin(a) * r};
        m.velocity = {std::cos(a) * (0.6f + 0.8f * u(rng_)), 0.5f + 0.9f * u(rng_), std::sin(a) * (0.6f + 0.8f * u(rng_))};
        m.lifetime = 0.6f + 0.6f * u(rng_);
        m.size = 0.04f + 0.06f * u(rng_);
        m.phase = 6.28f * u(rng_);
        motes_.push_back(m);
    }
}

void AmbientMotes::update(float dt, const nu::Vec3& around) {
    time_ += dt;
    const nu::Vec3 went = around - around_;
    around_ = around;
    const nu::Vec3 size = max_ - min_;
    for (Mote& m : motes_) {
        if (m.ember || m.puff) {
            continue;
        }
        m.position -= went; // ash is kept relative to him: what he leaves behind comes in again ahead
        for (int k = 0; k < 3; k += 2) {
            m.position[k] -= std::floor((m.position[k] - min_[k]) / size[k]) * size[k];
        }
    }
    for (Mote& m : motes_) {
        m.age += dt;
        const float sway = std::sin(time_ * 0.9f + m.phase);
        m.position += (m.velocity + nu::Vec3{sway * (m.ember ? 0.35f : 0.12f), 0.0f, 0.0f}) * dt;
        if (m.ember) {
            m.velocity.y *= std::exp(-0.6f * dt); // cool and slow as they rise
        } else if (m.puff) {
            m.velocity *= std::exp(-3.0f * dt); // the air takes it
            m.velocity.y -= 1.2f * dt;
        }
    }
    for (Mote& m : motes_) {
        if (!m.ember && !m.puff && (m.age >= m.lifetime || m.position.y < min_.y)) {
            respawnAsh(m, false);
        }
    }
    motes_.erase(std::remove_if(motes_.begin(), motes_.end(),
                                [](const Mote& m) { return (m.ember || m.puff) && m.age >= m.lifetime; }),
                 motes_.end());
}

void AmbientMotes::appendDraws(const SpriteView& view, std::vector<nu::DrawItem>& out) const {
    for (Mote m : motes_) {
        if (!m.ember && !m.puff) {
            m.position += around_;
        }
        const float life = std::clamp(m.age / m.lifetime, 0.0f, 1.0f);
        const float fade = std::min(1.0f, life * 6.0f) * (1.0f - life);
        if (m.ember) { // a spark, drawn out along its flight, cooling from yellow to red
            const float heat = 1.0f - life;
            const float speed = glm::length(m.velocity);
            nu::DrawItem d = view.along(m.position, m.velocity + nu::Vec3{0.0f, 0.01f, 0.0f}, m.size * 0.7f, m.size * (1.0f + 0.8f * speed));
            const float gutter = 0.75f + 0.25f * std::sin(time_ * 23.0f + m.phase * 5.0f);
            d.material.baseColor = {0.0f, 0.0f, 0.0f, 1.0f};
            d.material.emissive = {9.0f * fade * gutter, (1.2f + 3.6f * heat * heat) * fade * gutter, 0.9f * heat * heat * fade, 1.0f};
            d.material.mapFlags = nu::kMapSoftSprite;
            d.blend = nu::BlendMode::Additive;
            out.push_back(d);
            continue;
        }
        // Ash: a flake, tumbling (it thins as it turns edge-on).
        const float turn = 0.35f + 0.65f * std::abs(std::sin(time_ * 1.7f + m.phase));
        const float size = m.size * (m.puff ? 3.4f : 1.7f);
        nu::DrawItem d = view.facing(m.position, size, size * (m.puff ? 1.0f : turn));
        d.material.baseColor = {0.42f, 0.41f, 0.40f, (m.puff ? 0.5f : 0.95f) * std::min(1.0f, fade * 1.6f)};
        d.material.mapFlags = nu::kMapSoftSprite;
        d.blend = nu::BlendMode::Alpha;
        out.push_back(d);
    }
}

} // namespace nine
