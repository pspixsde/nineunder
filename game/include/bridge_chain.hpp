#pragma once

// One of the two chains that hold up the drawbridge, link by link: from its anchor round the drum on a pylon to the ring on
// the leaf. It keeps its length: when the leaf falls, the loose end is dragged up over the drum, and the drum turns with it.
// No GPU code. World space, metres. What is drawn: kit pieces `toll_link`, `pylon`, `pylon_drum` (kit_journey.py).

#include "level_ground.hpp"
#include "map_data.hpp"

#include "nu/math/math.hpp"

#include <vector>

namespace nine {

// The pylon as modelled (pylon() in kit_journey.py).
inline constexpr float kPylonTop = 10.55f;     ///< Its stone ends here,
inline constexpr float kPylonHalf = 1.12f;     ///< this far from its middle.
inline constexpr float kDrumHeight = 12.30f;   ///< The middle of the drum's groove, over the pylon's foot.
inline constexpr float kDrumRadius = 0.98f;    ///< Where the middle of a chain runs round it.
inline constexpr float kTollPitch = 1.04f;     ///< From link to link, pulled tight.
inline constexpr float kTollHalfWidth = 0.43f; ///< A link reaches this far from its middle, across.

inline constexpr float kShackleHeight = 2.8f;  ///< Where an anchor holds its chain.
inline constexpr float kTollSag = 1.5f;        ///< How far it hangs below the straight line to the drum.

/// Which anchor's chain runs over which pylon (indices into the map's objects), and the way it goes: every anchor's nearest.
struct TollLine {
    size_t anchor = 0;
    size_t pylon = 0;
    HangingChain chain;
};
[[nodiscard]] std::vector<TollLine> tollLines(const ArenaMap& map);

/// The lie of the land under a chain: heights on a grid.
struct ChainFloor {
    static constexpr float kCell = 0.5f;
    nu::Vec2 origin{};
    int nx = 0;
    int nz = 0;
    std::vector<float> height;
    std::vector<float> ink; ///< Level of the ink there; far below the land where there is none.

    [[nodiscard]] float at(const std::vector<float>& grid, nu::Vec2 p) const;
};

class BridgeChain {
public:
    struct Landing { ///< Part of it has just hit the ground.
        nu::Vec3 at{};
        float speed = 0.0f;
        bool ink = false;
    };

    /// Whole and at rest. `foot`: of the pylon. `sag`: metres below the straight line from the anchor to the drum.
    void hang(const nu::Vec3& shackle, const nu::Vec3& foot, float yaw, const nu::Vec3& ring, float sag);
    /// The anchor has let go of it.
    void snap();
    /// `ring`: where the leaf's ring is at the end of the step. `running`: the drum turns freely; otherwise it brakes, and its pawl holds the chain.
    std::vector<Landing> step(float dt, const nu::Vec3& ring, bool running, const ChainFloor* floor);
    /// Runs on until it lies still.
    void settle(const nu::Vec3& ring, bool running, const ChainFloor* floor);

    [[nodiscard]] bool still() const { return still_; }
    [[nodiscard]] bool loose() const { return loose_; }
    [[nodiscard]] size_t links() const { return nodes_.empty() ? 0 : nodes_.size() - 1; }
    [[nodiscard]] float pitch() const { return pitch_; }
    /// The joint before link `index`; the last one is the ring.
    [[nodiscard]] const nu::Vec3& joint(size_t index) const { return nodes_[index].at; }
    /// x along the link; `back`: seconds before the end of the last step.
    [[nodiscard]] nu::Mat4 link(size_t index, float back) const;
    /// How far the drum has turned (radians about +Y).
    [[nodiscard]] float drumTurn(float back) const;
    /// How fast it turns now, radians a second.
    [[nodiscard]] float drumSpeed() const { return dt_ > 0.0f ? (turn_ - turnBefore_) / dt_ : 0.0f; }

private:
    struct Node {
        nu::Vec3 at{};
        nu::Vec3 was{};    ///< One substep ago.
        nu::Vec3 before{}; ///< One step ago.
        float weight = 1.0f; ///< Inverse mass: 0 is held.
        float aground = 1.0f; ///< Seconds since it last lay on something.
    };

    [[nodiscard]] bool onDrum(const nu::Vec3& p, float margin) const;
    void substep(float h, const nu::Vec3& ring, const ChainFloor* floor, float drag, std::vector<Landing>& landed);
    void solveLengths();
    void solveContacts(const ChainFloor* floor);
    void turnLinks(float dt, const ChainFloor* floor);

    std::vector<Node> nodes_; ///< The first at the anchor, the last at the leaf.
    std::vector<nu::Vec3> up_;
    std::vector<nu::Vec3> upBefore_;
    std::vector<nu::Vec3> along_; ///< Scratch of solveLengths.
    std::vector<float> diagonal_;
    std::vector<float> pull_;
    nu::Vec3 foot_{};
    nu::Vec3 drum_{};
    float yaw_ = 0.0f;
    float pitch_ = kTollPitch;
    float turn_ = 0.0f;
    float turnBefore_ = 0.0f;
    float dt_ = 1.0f / 60.0f;
    float calm_ = 0.0f;   ///< Seconds since anything pulled at it: it comes to rest sooner and sooner.
    float quiet_ = 0.0f;  ///< Seconds it has hardly moved.
    bool loose_ = false;
    bool running_ = false;
    bool runOut_ = false;  ///< The drum has stopped, the chain not yet.
    bool braking_ = false; ///< The drum is stopping; its pawl bites once it is slow.
    bool still_ = true;
};

} // namespace nine
