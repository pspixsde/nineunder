#include "body_fire.hpp"

#include "game_math.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

constexpr size_t kMaxDrops = 160;
constexpr size_t kMaxEmbers = 420;
constexpr size_t kCalmFlares = 3;  // cracks burning at once while he is himself ...
constexpr size_t kFuryFlares = 17; // ... and in the ultimate
constexpr float kGlowUp = 0.22f;   // s the crack heats before the first flame
constexpr float kCool = 0.9f;      // s it glows on after the last
constexpr float kChest = 1.45f;    // m, bind pose: above this, flames stay low; the crosshair is up there

/// The air he stirs up: slow eddies, so neighbouring embers drift together.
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
    flares_.clear();
    embers_.clear();
    drops_.clear();
    nextFlare_ = 0.6f;
    heat_ = hands_ = fury_ = speed_ = 0.0f;
}

void BodyFire::addEmber(const nu::Vec3& at, const nu::Vec3& velocity) {
    if (embers_.size() >= kMaxEmbers) {
        return;
    }
    Ember e;
    e.position = at;
    e.velocity = velocity;
    e.lifetime = 0.45f + 1.7f * unit() * unit() + 0.4f * unit();
    const float grain = unit();
    e.size = 0.0030f + 0.0055f * grain * grain * grain; // dust, mostly
    e.phase = 40.0f * unit();
    embers_.push_back(e);
}

void BodyFire::addDrop(const nu::Vec3& at, const nu::Vec3& velocity, float size) {
    if (drops_.size() < kMaxDrops) {
        Drop d;
        d.position = at;
        d.velocity = velocity;
        d.size = size;
        drops_.push_back(d);
    }
}

void BodyFire::update(float dt, const PlayerAnimator& body, float heat, float ground, float fury) {
    if (!body.ready() || dt <= 0.0f) {
        return;
    }
    lastDt_ = dt;
    time_ += dt;
    ground_ = ground;
    fury_ = fury;
    heat_ += (heat - heat_) * (1.0f - std::exp(-6.0f * dt));
    const float phase = body.actionPhase(PlayerAction::Reload);
    const float hands = std::max(body.castFlash(), phase > 0.0f && phase < 0.8f ? std::min(phase * 3.0f, (0.8f - phase) * 4.0f) : 0.0f);
    hands_ += (std::min(hands, 1.0f) * std::min(1.0f, heat) - hands_) * (1.0f - std::exp(-14.0f * dt));
    const nu::Vec3 at{body.modelTransform()[3]};
    const float speed = jumped(lastAt_, at) ? 0.0f : glm::length(at - lastAt_) / dt;
    speed_ += (speed - speed_) * (1.0f - std::exp(-6.0f * dt));
    lastAt_ = at;

    drift(dt);
    kindle(body, dt);
    for (Flare& flare : flares_) {
        burn(flare, body, dt);
    }
    std::erase_if(flares_, [](const Flare& f) { return f.licks.empty() && f.age > f.burns + kCool; });
}

void BodyFire::drift(float dt) {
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
            d.lifetime = 0.8f + 0.9f * unit();
        }
    }
    std::erase_if(drops_, [](const Drop& d) { return d.age >= d.lifetime; });
}

void BodyFire::kindle(const PlayerAnimator& body, float dt) {
    const std::vector<Fissure>& fissures = body.fissures();
    if (fissures.empty()) {
        return;
    }
    const auto burning = [&](bool hand) {
        return static_cast<size_t>(std::count_if(flares_.begin(), flares_.end(), [&](const Flare& f) {
            return fissures[f.fissure].hand == hand && f.age < f.burns;
        }));
    };
    // Now and then, unless he is cold. Being hit or casting heats him, and it comes more often.
    nextFlare_ -= dt * std::min(heat_, 2.5f) * (1.0f + 31.0f * fury_);
    if (nextFlare_ <= 0.0f && heat_ > 0.3f) {
        nextFlare_ = 1.3f + 3.2f * unit(); // calm, something burns on him about a quarter of the time
        const auto most = static_cast<size_t>(std::lround(glm::mix(static_cast<float>(kCalmFlares), static_cast<float>(kFuryFlares), fury_)));
        if (burning(false) < most) {
            const float grand = unit() * unit();
            ignite(body, false, 0.35f + 0.55f * unit() + 0.45f * fury_, 0.62f + 0.38f * grand + 0.45f * fury_);
        }
    }
    if (hands_ > 0.12f) { // his claws burn while he works the fire
        while (burning(true) < 4 && ignite(body, true, 0.25f, 0.9f)) {
            flares_.back().held = true;
        }
    }

    // A stray ember; more when he moves.
    const Fissure& any = fissures[static_cast<size_t>(unit() * 0.999f * static_cast<float>(fissures.size()))];
    const auto from = body.onSkin(any.roots.front(), false);
    if (unit() < dt * std::min(heat_, 1.5f) * (1.6f + 0.55f * speed_ + 26.0f * fury_)) {
        addEmber(from.position + from.normal * 0.02f, from.normal * (0.3f + 0.6f * unit()) + spread(0.25f) + nu::Vec3{0.0f, 0.4f + 0.8f * unit(), 0.0f});
    }
    if (unit() < dt * fury_ * 34.0f) { // melt running off him
        addDrop(from.position + from.normal * 0.02f, from.normal * (0.3f + 1.4f * unit() * unit()) + nu::Vec3{0.0f, 0.9f * unit(), 0.0f},
                0.007f + 0.011f * unit() * unit());
    }
    // And slow drops off the claws.
    for (const nu::Mat4& palm : body.palms()) {
        if (unit() < dt * std::min(heat_, 1.6f) * (0.35f + 0.08f * speed_ + 5.0f * hands_)) {
            addDrop(nu::Vec3{palm[3]} + spread(0.05f), spread(0.2f), 0.004f + 0.005f * unit());
        }
    }
}

bool BodyFire::ignite(const PlayerAnimator& body, bool hand, float burns, float strength) {
    const std::vector<Fissure>& fissures = body.fissures();
    // The best of a few throws: the one furthest from everything that burns already.
    size_t best = fissures.size();
    float clear = 0.0f;
    for (int i = 0; i < 24; ++i) {
        const auto pick = static_cast<size_t>(unit() * 0.999f * static_cast<float>(fissures.size()));
        if (fissures[pick].hand != hand) {
            continue;
        }
        const SkinPoint& middle = fissures[pick].roots.front();
        // Fire comes out upward: seldom from under an arm, and calm he keeps it to his back, shoulders and arms.
        float nearest = (0.7f + 0.6f * unit()) * (middle.normal.y < -0.35f ? 0.3f : 1.0f) *
                        glm::mix(glm::smoothstep(0.5f, 1.3f, middle.position.y) + 0.12f, 1.0f, fury_);
        for (const Flare& f : flares_) {
            nearest = std::min(nearest, glm::length(fissures[f.fissure].roots.front().position - middle.position));
        }
        if (nearest > std::max(clear, 0.02f)) {
            clear = nearest;
            best = pick;
        }
    }
    if (best == fissures.size()) {
        return false;
    }
    Flare flare;
    flare.fissure = best;
    flare.burns = kGlowUp + burns;
    flare.strength = strength;
    flare.age = hand ? kGlowUp : 0.0f; // no waiting for a cast
    flare.at = body.onSkin(fissures[best].roots.front(), false).position;
    const size_t licks = std::min(fissures[best].roots.size(), static_cast<size_t>(4.0f + 3.0f * unit()));
    flare.licks.resize(licks);
    for (size_t i = 0; i < licks; ++i) {
        light(flare.licks[i], flare, body, (hand ? 0.0f : kGlowUp) + 0.22f * unit());
    }
    flares_.push_back(std::move(flare));
    return true;
}

void BodyFire::light(Lick& lick, const Flare& flare, const PlayerAnimator& body, float delay) {
    const Fissure& fissure = body.fissures()[flare.fissure];
    lick.root = static_cast<size_t>(unit() * 0.999f * static_cast<float>(fissure.roots.size()));
    lick.age = -delay;
    lick.lifetime = 0.34f + 0.34f * unit();
    const float grand = unit();
    lick.height = (0.20f + 0.24f * grand * grand) * flare.strength;
    if (fissure.roots.front().position.y > kChest) {
        lick.height *= 0.75f;
    }
    lick.width = 0.40f + 0.22f * unit();
    lick.seed = 61.0f * unit();
    const auto at = body.onSkin(fissure.roots[lick.root], false);
    lick.lean = glm::normalize(at.normal * 0.6f + nu::Vec3{0.0f, 1.0f, 0.0f} - flare.drift * 0.16f);
}

void BodyFire::burn(Flare& flare, const PlayerAnimator& body, float dt) {
    const Fissure& fissure = body.fissures()[flare.fissure];
    const auto middle = body.onSkin(fissure.roots.front(), false);
    nu::Vec3 v = (middle.position - flare.at) / dt;
    if (glm::length(v) > 40.0f) {
        v = nu::Vec3{0.0f}; // teleported
    }
    flare.at = middle.position;
    flare.drift += (v - flare.drift) * (1.0f - std::exp(-12.0f * dt));
    flare.age += dt;
    if (flare.held) {
        flare.burns = hands_ > 0.12f ? flare.age + 0.1f : std::min(flare.burns, flare.age);
    }
    const bool lit = flare.age < flare.burns && heat_ > 0.2f;
    const float glow = lit ? 1.0f : 0.0f;
    flare.heat += (glow - flare.heat) * (1.0f - std::exp(-(lit ? 9.0f : 3.2f) * dt));

    for (Lick& lick : flare.licks) {
        lick.age += dt;
        const auto at = body.onSkin(fissure.roots[lick.root], false);
        // Off the rock and up; the air holds it back when he moves.
        const nu::Vec3 want = glm::normalize(at.normal * 0.45f + nu::Vec3{0.0f, 1.0f, 0.0f} - flare.drift * 0.17f);
        lick.lean = glm::normalize(lick.lean + (want - lick.lean) * (1.0f - std::exp(-11.0f * dt)));
        if (lick.age >= lick.lifetime) {
            if (lit) {
                light(lick, flare, body, 0.10f * unit());
            } else {
                lick.out = true;
            }
        } else if (lick.age > 0.0f && unit() < dt * 2.6f * flare.strength) { // it spits
            addEmber(at.position + lick.lean * (0.6f * lick.height * unit()),
                     flare.drift * 0.35f + lick.lean * (0.5f + 1.3f * unit()) + spread(0.25f + 0.9f * unit() * unit()));
        }
    }
    std::erase_if(flare.licks, [](const Lick& l) { return l.out; });
}

void BodyFire::splash(const nu::Vec3& at, int count) {
    for (int i = 0; i < count; ++i) {
        const float a = 6.2831853f * unit();
        const float out = 1.2f + 2.6f * unit();
        addDrop({at.x, std::max(at.y, ground_ + 0.1f), at.z}, {std::cos(a) * out, 2.0f + 3.2f * unit(), std::sin(a) * out},
                0.007f + 0.011f * unit());
    }
}

void BodyFire::appendHotSpots(const PlayerAnimator& body, std::vector<nu::Vec4>& out) const {
    for (const Flare& f : flares_) {
        if (f.heat > 0.02f) {
            out.emplace_back(body.fissures()[f.fissure].roots.front().position, f.heat * std::min(f.strength, 1.0f));
        }
    }
}

void BodyFire::appendLights(const PlayerAnimator& body, std::vector<nu::PointLight>& out) const {
    if (fury_ > 0.5f) {
        return; // the ultimate has its own
    }
    int lights = 0;
    for (const Flare& f : flares_) {
        if (f.heat > 0.05f && !f.held && ++lights <= 2) {
            const auto at = body.onSkin(body.fissures()[f.fissure].roots.front(), true);
            const float flicker = 0.8f + 0.2f * std::sin(time_ * 23.0f + static_cast<float>(f.fissure) * 1.7f) * std::sin(time_ * 13.0f);
            out.push_back({at.position + at.normal * 0.22f + nu::Vec3{0.0f, 0.1f, 0.0f}, 1.1f, {1.0f, 0.40f, 0.09f}, 1.1f * f.heat * f.strength * flicker});
        }
    }
}

void BodyFire::appendDraws(const SpriteView& view, const PlayerAnimator& body, float alpha, std::vector<nu::DrawItem>& out) const {
    constexpr float kShutter = 0.018f; // s: how long a moving speck smears
    const float back = (1.0f - alpha) * lastDt_;
    for (const Flare& f : flares_) {
        const Fissure& fissure = body.fissures()[f.fissure];
        for (const Lick& lick : f.licks) {
            const float life = (lick.age - back) / lick.lifetime;
            if (life <= 0.0f || life >= 1.0f) {
                continue;
            }
            const auto root = body.onSkin(fissure.roots[lick.root], true);
            const float lens = glm::smoothstep(1.0f, 2.2f, glm::length(root.position - view.eye()));
            if (lens > 0.02f) {
                appendLick(view, root.position + root.normal * 0.012f, lick.lean, lick.height, lick.width, 1.0f, lens, life, lick.seed, out);
            }
        }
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
