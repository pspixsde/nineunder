#pragma once

#include "arena_fx.hpp"
#include "player_animator.hpp"

#include <array>
#include <random>
#include <vector>

namespace nine {

/// The fire that lives in Scoriath (presentation only). He is rock over melt, not a torch: now and then a crack
/// heats up, a few flames lick out of it, spit embers and die. The ultimate opens many at once. Every flame is
/// rooted in a point of his skin and drawn from where that point is this frame. With it: embers, cooling as they
/// drift, and drops of melt that fall from his claws and cool on the ground.
class BodyFire {
public:
    void reset();
    /// `heat` 0 (cold, dead) .. 1 (idle) .. 3 (ultimate). `ground`: the floor under him.
    /// `fury` 0..1, the ultimate: cracks burn all over him, and melt pours off him.
    void update(float dt, const PlayerAnimator& body, float heat, float ground, float fury);
    /// Throws `count` drops of melt out from `at` (the reload's impact).
    void splash(const nu::Vec3& at, int count);
    /// Start of every tick, as PlayerAnimator::holdPose.
    void hold() { lastDt_ = 0.0f; }
    /// `alpha`: how far from the held state to the last update (0..1) to draw. `body` at its drawn pose.
    void appendDraws(const SpriteView& view, const PlayerAnimator& body, float alpha, std::vector<nu::DrawItem>& out) const;
    /// Where the rock round a burning crack glows (bind pose), hottest first come.
    void appendHotSpots(const PlayerAnimator& body, std::vector<nu::Vec4>& out) const;
    void appendLights(const PlayerAnimator& body, std::vector<nu::PointLight>& out) const;

private:
    /// One flame, from its root in a crack to its tip. A crack burns by lighting one after another.
    struct Lick {
        size_t root = 0; ///< Into Fissure::roots.
        float age = 0.0f; ///< < 0: not lit yet.
        float lifetime = 0.4f;
        float height = 0.2f;
        float width = 0.6f; ///< Share of the height.
        float seed = 0.0f;
        nu::Vec3 lean{0.0f, 1.0f, 0.0f}; ///< The way it burns, slow to follow him.
        bool out = false;
    };
    /// A crack flaring up: it glows, burns, and cools.
    struct Flare {
        size_t fissure = 0;
        float age = 0.0f;
        float burns = 0.8f; ///< Seconds it keeps lighting flames.
        float strength = 1.0f;
        float heat = 0.0f;  ///< 0..1, what the rock shows.
        bool held = false;  ///< Burns on while his hands work the fire.
        nu::Vec3 at{0.0f};  ///< Last tick's place, for its speed.
        nu::Vec3 drift{0.0f};
        std::vector<Lick> licks;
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

    void kindle(const PlayerAnimator& body, float dt);
    /// Lights a crack that is not burning, away from the ones that are. False if there is none.
    bool ignite(const PlayerAnimator& body, bool hand, float burns, float strength);
    void burn(Flare& flare, const PlayerAnimator& body, float dt);
    void light(Lick& lick, const Flare& flare, const PlayerAnimator& body, float delay);
    void drift(float dt);
    void addEmber(const nu::Vec3& at, const nu::Vec3& velocity);
    void addDrop(const nu::Vec3& at, const nu::Vec3& velocity, float size);
    [[nodiscard]] float unit() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng_); }
    [[nodiscard]] nu::Vec3 spread(float r) { return nu::Vec3{unit() - 0.5f, unit() - 0.5f, unit() - 0.5f} * (2.0f * r); }

    std::vector<Flare> flares_;
    std::vector<Ember> embers_;
    std::vector<Drop> drops_;
    float nextFlare_ = 0.6f; ///< Seconds.
    float lastDt_ = 0.0f;    ///< 0 when nothing moved this tick.
    float heat_ = 0.0f;
    float hands_ = 0.0f; ///< Extra fire in the claws: a cast or the reload.
    float ground_ = 0.0f;
    float fury_ = 0.0f;
    float speed_ = 0.0f; ///< His own, m/s.
    nu::Vec3 lastAt_{0.0f};
    float time_ = 0.0f;
    std::mt19937 rng_{7u};
};

} // namespace nine
