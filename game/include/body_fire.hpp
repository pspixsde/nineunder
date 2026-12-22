#pragma once

#include "arena_fx.hpp"
#include "player_animator.hpp"

#include <array>
#include <random>
#include <vector>

namespace nine {

/// The fire that lives on Scoriath (presentation only): flames out of the cracks in his back,
/// shoulders and forearms, trailing his movement; embers off them; and drops of melt that fall
/// from his claws and cool on the ground.
class BodyFire {
public:
    void reset();
    /// `heat` 0 (cold, dead) .. 1 (idle) .. 3 (ultimate). `ground`: the floor under him.
    void update(float dt, const PlayerAnimator& body, float heat, float ground);
    /// Throws `count` drops of melt out from `at` (the reload's impact).
    void splash(const nu::Vec3& at, int count);
    void appendDraws(const SpriteView& view, std::vector<nu::DrawItem>& out) const;

private:
    struct Drop {
        nu::Vec3 position{0.0f};
        nu::Vec3 velocity{0.0f};
        float age = 0.0f;
        float lifetime = 1.0f;
        float size = 0.05f;
        bool melt = false;   ///< Falls and cools on the ground; otherwise an ember, rising.
        bool landed = false;
    };

    void add(const Drop& drop);

    std::array<nu::Vec3, PlayerAnimator::kVentCount> vents_{};    ///< World.
    std::array<nu::Vec3, PlayerAnimator::kVentCount> drift_{};    ///< Smoothed velocity of each vent.
    std::vector<Drop> drops_;
    float heat_ = 0.0f;
    float hands_ = 0.0f; ///< Extra fire in the claws: a cast or the reload.
    float ground_ = 0.0f;
    float time_ = 0.0f;
    bool settled_ = false;
    std::mt19937 rng_{7u};
};

} // namespace nine
