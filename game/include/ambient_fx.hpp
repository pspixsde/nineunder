#pragma once

#include "arena_fx.hpp"

#include "nu/math/math.hpp"
#include "nu/render/renderer.hpp"

#include <random>
#include <vector>

namespace nine {

/// Drifting ash and rising embers that fill the air over the arena (presentation only).
class AmbientMotes {
public:
    /// `min..max` is the volume ash drifts through, around the point `update` is given.
    void init(const nu::Vec3& min, const nu::Vec3& max, int ashCount);
    /// Embers rise from `origin` (e.g. braziers); `rate` per second.
    void emitEmbers(const nu::Vec3& origin, float rate, float dt);
    /// A burst of ash kicked up from the ground (a heavy footfall), `count` motes.
    void puffAsh(const nu::Vec3& origin, int count);
    void update(float dt, const nu::Vec3& around);
    void appendDraws(const SpriteView& view, std::vector<nu::DrawItem>& out) const;

private:
    struct Mote {
        nu::Vec3 position{};
        nu::Vec3 velocity{};
        float age = 0.0f;
        float lifetime = 1.0f;
        float size = 0.05f;
        float phase = 0.0f;
        bool ember = false;
        bool puff = false; ///< Kicked-up ash: falls back and is removed, never respawned.
    };

    void respawnAsh(Mote& m, bool anywhere);

    std::vector<Mote> motes_;
    nu::Vec3 min_{};
    nu::Vec3 max_{};
    nu::Vec3 around_{};
    float time_ = 0.0f;
    std::mt19937 rng_{1337u};
};

} // namespace nine
