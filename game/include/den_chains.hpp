#pragma once

// The two chains across the mouth of the Wardens' den, link by link, and the beats of the clip in which the twins haul them
// down (`emerge`, chr_warden/emerge.py: keep both in step). No GPU code. Everything here is in the den's own space, in
// metres: x across its mouth, y up, z the way out.

#include "nu/math/math.hpp"

#include <array>
#include <span>
#include <vector>

namespace nine {

inline constexpr float kEmergeSeconds = 8.0f;
inline constexpr float kEmergeHook = 3.28f;              ///< The notch under his crescent comes down on the chains.
inline constexpr std::array<float, 2> kEmergeBreaks{3.62f, 4.50f}; ///< The upper one gives, then the lower one.
inline constexpr float kEmergeBites = 4.68f;             ///< With nothing left to hold it his axe goes into the stone.
inline constexpr float kTwinBehind = 0.22f;              ///< The second twin is this much later in everything.
inline constexpr float kWardenHeight = 4.0f;             ///< Twice his halfHeight: the clip was fitted to the chains at this size.

/// His side of the mouth, so that both carry the axe on the open side, clear of the piers, and the lantern along the wall.
[[nodiscard]] constexpr float twinSide(bool mirrored) { return mirrored ? -1.0f : 1.0f; }
/// Metres the clip has walked him by `t`, at model scale 1.
[[nodiscard]] float emergeTravel(float t);
/// Where he stands `t` seconds into the clip. `side`: -1 or 1, his side of the mouth.
[[nodiscard]] nu::Vec3 emergeSpot(float t, float side);

/// Where a chain lies in his axe, from the joint in his grip: between the haft and the crescent's lower horn (NOTCH in emerge.py).
[[nodiscard]] constexpr nu::Vec4 axeNotch(bool mirrored) { return {mirrored ? -0.219f : 0.219f, 0.398f, 1.225f, 1.0f}; }

class DenChains {
public:
    /// One of the twins at work.
    struct Hauler {
        nu::Vec3 notch{};   ///< Where a chain lies in his axe.
        float time = -1.0f; ///< Into the clip.
    };
    /// Something solid that chains fall over: a capsule.
    struct Body {
        nu::Vec3 from{};
        nu::Vec3 to{};
        float radius = 0.5f;
    };
    struct Break {
        nu::Vec3 at{};
        size_t chain = 0; ///< 0: the upper one.
    };

    DenChains() { hang(); }
    /// Both whole, at rest.
    void hang();
    /// Both down, as the twins leave them.
    void tearDown();
    /// Returns what broke in this step.
    std::vector<Break> step(float dt, std::span<const Hauler> twins = {}, std::span<const Body> bodies = {});

    [[nodiscard]] bool still() const { return still_; }
    [[nodiscard]] size_t links() const { return links_.size(); }
    /// x along the link; `back`: seconds before the end of the last step.
    [[nodiscard]] nu::Mat4 link(size_t index, float back) const;
    /// The lowest point of both.
    [[nodiscard]] float lowest() const;

private:
    struct Node {
        nu::Vec3 at{};
        nu::Vec3 was{};    ///< One substep ago.
        nu::Vec3 before{}; ///< One step ago.
        bool fixed = false;
    };
    struct Link {
        size_t a = 0;
        size_t b = 0;
        float length = 0.0f;
        nu::Vec3 up{0.0f, 1.0f, 0.0f};
        nu::Vec3 upBefore{0.0f, 1.0f, 0.0f};
    };
    struct Hold {
        size_t node = 0;
        nu::Vec3 from{};
        nu::Vec3 notch{};
        bool on = false;
        bool done = false;
    };
    struct Run { ///< One chain: its first node and link, and how many links it has. Links that broke out keep their places.
        size_t node = 0;
        size_t link = 0;
        size_t count = 0;
    };

    Break breakAt(size_t chain, size_t node, float side, float whip);
    void solve(std::span<const Body> bodies);
    void rest(float seconds);

    std::vector<Node> nodes_;
    std::vector<Link> links_;
    std::array<Run, 2> runs_{};
    std::array<std::array<Hold, 2>, 2> holds_{}; ///< [chain][twin]
    float dt_ = 1.0f / 60.0f;
    bool still_ = true;
};

} // namespace nine
