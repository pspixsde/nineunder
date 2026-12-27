#pragma once

// The XP he earns on its way to him (looks only: it counts the moment it is earned). It gathers in what lies there, a body or
// broken pieces, seeps down to the ground, scuttles over it like a beetle and runs up his legs into him.
// No GPU code, so the tests can run it; where it comes from and how it is drawn: game_xp.cpp.

#include "nu/math/math.hpp"

#include <array>
#include <functional>
#include <random>
#include <vector>

namespace nine {

/// How much there is to see of a prize. It grows slower than the XP: a Warden must not flood the screen, an urn must still show.
struct XpLook {
    int bits = 0;
    float heat = 0.0f; ///< Brightness of each.
    float size = 0.0f; ///< Metres across.
};
[[nodiscard]] XpLook xpLook(int xp);

/// Him, as posed this tick.
struct XpGoal {
    nu::Vec3 feet{0.0f};
    std::array<std::array<nu::Vec3, 3>, 2> legs{}; ///< Hip, knee, ankle (PlayerAnimator::legJoints).
    nu::Vec3 core{0.0f};                           ///< In his chest: where it ends.
};

struct XpBit {
    enum class Way { Seep, Crawl, Climb };
    static constexpr int kTail = 9;

    Way way = Way::Seep;
    nu::Vec3 position{0.0f};
    nu::Vec3 last{0.0f}; ///< A tick ago.
    std::array<nu::Vec3, kTail> tail{}; ///< Where it has been, newest first.
    int tailCount = 0;
    float tailWait = 0.0f;
    float age = 0.0f;
    float due = 1.5f; ///< The age it should reach his feet at, however far they are by then.
    float seed = 0.0f;
    float heat = 1.0f;
    float size = 0.03f;
    float climb = 0.0f; ///< 0 at his foot .. 1 in his chest.
    int leg = 0;
    int prize = 0;      ///< Bits of one prize share a light.

    /// 0..1: it glows up where it gathers and goes out as it sinks into him.
    [[nodiscard]] float shown() const;
};

inline constexpr float kXpLongest = 4.0f; ///< Seconds after which a bit is in him, wherever he went.

class XpTrails {
public:
    /// Height of what a bit crawls on at a point: the ground, or the ink over it.
    using Ground = std::function<float(const nu::Vec3&)>;

    void reset();
    /// One bit gathers at `from`. `away`: how far he is from there now.
    void add(const nu::Vec3& from, const XpLook& look, float away, int prize);
    void update(float dt, const XpGoal& goal, const Ground& ground);

    [[nodiscard]] const std::vector<XpBit>& bits() const { return bits_; }
    /// 0..1: how much has just gone into him.
    [[nodiscard]] float warmth() const { return warmth_; }

private:
    void crawl(XpBit& b, float dt, const XpGoal& goal, const Ground& ground);

    std::vector<XpBit> bits_;
    float warmth_ = 0.0f;
    std::mt19937 rng_{91u};
};

} // namespace nine
