#pragma once

// Props that shots break: how many hits they take, how they lean while they are failing, and how
// their pieces fly. No GPU or physics-engine code, so the tests can run it; the game side is
// game_breakables.cpp, the models come from assets/source/env/kit_breakables.py.

#include "map_data.hpp"
#include "tuning.hpp"

#include "nu/math/math.hpp"

namespace nine {

enum class PropStage : uint8_t {
    Whole,
    Hurt,  ///< Cracked or bent (`<piece>_hurt`).
    Broken ///< Only the pile is left (`<piece>_rest`).
};

/// What has happened to one placed prop. `lean` tips it over the edge of its foot: its direction
/// (x, z) is where the top goes, its length the angle in radians.
struct Breakable {
    int hits = 0;
    bool broken = false;
    float brokenAge = 0.0f;
    nu::Vec2 lean{0.0f};
    nu::Vec2 leanVelocity{0.0f};
    nu::Vec2 leanRest{0.0f}; ///< Where the wobble settles.
    bool hangs = false;      ///< Swings from its ring instead (the lean is then the way its foot goes).

    [[nodiscard]] bool touched() const { return hits > 0; }
    [[nodiscard]] bool moving() const;
};

/// Hits it takes to break; 0 for what does not break.
[[nodiscard]] int hitsToBreak(MapObjectKind kind, const BreakableTuning& tuning);

/// XP he gets for breaking one himself; 0 for a full husk (its Imp pays) and for a toll chain's anchor (he has to).
[[nodiscard]] int breakableXp(MapObjectKind kind, int variant, const BreakableTuning& tuning);

/// Radius (m, before scale) within which a lava wave or a blast reaches the prop.
[[nodiscard]] float breakableRadius(MapObjectKind kind);

[[nodiscard]] PropStage propStage(const Breakable& state, int needed);

/// Counts `power` hits from the flat direction `dir` and tips the prop that way. True if it broke.
bool strikeBreakable(Breakable& state, MapObjectKind kind, int needed, int power, const nu::Vec3& dir);

/// The wobble after a hit.
void updateBreakable(Breakable& state, float dt);

/// The ring a hanging cage swings from, in its own space (kit_breakables.py).
inline constexpr nu::Vec3 kCageRing{0.0f, 2.78f, 0.0f};

/// The turn and the shift that lean the prop standing at `foot`: world = shift + turn * (p - foot) + foot.
struct LeanPose {
    nu::Quat turn{1.0f, 0.0f, 0.0f, 0.0f};
    nu::Vec3 shift{0.0f};
};
[[nodiscard]] LeanPose leanPose(MapObjectKind kind, const nu::Vec2& lean, float scale, bool hangs = false);

/// How a piece of a cage sets off when it gives way. World space, scaled.
struct CagePiece {
    nu::Vec3 at{0.0f};     ///< Its middle.
    nu::Vec3 half{0.1f};   ///< Half extents, standing.
    nu::Vec3 velocity{0.0f};
    nu::Vec3 spin{0.0f};
};
/// `middle`: the cage's axis. `push`: the flat way of the blow, length 1 or 0. `chance`: three numbers from -1 to 1.
/// Its uprights topple about their feet, its roof and rails only come loose. Nothing is thrown up.
void toppleCagePiece(CagePiece& piece, const nu::Vec3& middle, const nu::Vec3& push, const nu::Vec3& chance);

/// A flying piece: a box around the piece's middle that falls, bounces and ends up flat on the ground.
struct Shard {
    nu::Vec3 position{0.0f};
    nu::Vec3 velocity{0.0f};
    nu::Quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    nu::Vec3 spin{0.0f}; ///< Radians per second about each world axis.
    nu::Vec3 half{0.1f}; ///< Half extents, scaled.
    float age = 0.0f;
    float lifetime = 7.0f; ///< Then it sinks away.
    bool resting = false;
};

inline constexpr float kShardSink = 1.4f; ///< Seconds a shard takes to sink out of sight.

/// `ground`: surface height under the shard.
void updateShard(Shard& shard, float ground, float dt);

} // namespace nine
