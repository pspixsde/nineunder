#pragma once

#include "arena_fx.hpp"
#include "player_animator.hpp"

#include <array>
#include <random>
#include <vector>

namespace nine {

/// The fire that lives on Scoriath (presentation only): burning gas streaming out of the cracks in his
/// back, shoulders and forearms, left hanging in the air as he moves; embers torn off him, cooling as they
/// drift; and drops of melt that fall from his claws and cool on the ground.
class BodyFire {
public:
    void reset();
    /// `heat` 0 (cold, dead) .. 1 (idle) .. 3 (ultimate). `ground`: the floor under him.
    /// `fury` 0..1, the ultimate: he burns all over, higher, and melt pours off him.
    void update(float dt, const PlayerAnimator& body, float heat, float ground, float fury);
    /// Throws `count` drops of melt out from `at` (the reload's impact).
    void splash(const nu::Vec3& at, int count);
    /// Start of every tick, as PlayerAnimator::holdPose.
    void hold();
    /// `alpha`: how far from the held state to the last update (0..1) to draw.
    void appendDraws(const SpriteView& view, float alpha, std::vector<nu::DrawItem>& out) const;

private:
    /// A puff of burning gas. Many overlap into one flame.
    struct Puff {
        nu::Vec3 position{0.0f};
        nu::Vec3 velocity{0.0f};
        nu::Vec3 axis{0.0f, 1.0f, 0.0f}; ///< The way it stretches: away from him, and up.
        float age = 0.0f;
        float lifetime = 0.4f;
        float size = 0.2f;
        float seed = 0.0f;
        float stretch = 1.0f;
    };
    struct Ember {
        nu::Vec3 position{0.0f};
        nu::Vec3 velocity{0.0f};
        float age = 0.0f;
        float lifetime = 1.0f;
        float size = 0.006f;
        float phase = 0.0f;
    };
    /// Melt: falls, and cools where it lands.
    struct Drop {
        nu::Vec3 position{0.0f};
        nu::Vec3 velocity{0.0f};
        float age = 0.0f;
        float lifetime = 4.0f;
        float size = 0.03f;
        bool landed = false;
    };

    void spawn(float dt, const std::array<nu::Vec3, PlayerAnimator::kVentCount>& before);
    void rage(float dt, const PlayerAnimator& body);
    void add(const Drop& drop);

    std::array<nu::Vec3, PlayerAnimator::kVentCount> vents_{};    ///< World.
    std::array<nu::Vec3, PlayerAnimator::kVentCount> heldVents_{};
    float lastDt_ = 0.0f; ///< 0 when nothing moved this tick.
    std::array<nu::Vec3, PlayerAnimator::kVentCount> drift_{};    ///< Smoothed velocity of each vent.
    std::vector<Puff> puffs_;
    std::vector<Ember> embers_;
    std::vector<Drop> drops_;
    float heat_ = 0.0f;
    float hands_ = 0.0f; ///< Extra fire in the claws: a cast or the reload.
    float ground_ = 0.0f;
    float fury_ = 0.0f;
    std::array<nu::Vec3, PlayerAnimator::kBodyCount> body_{}; ///< Last tick's, for their speed.
    float time_ = 0.0f;
    bool settled_ = false;
    std::mt19937 rng_{7u};
};

} // namespace nine
