#pragma once

#include "enemy.hpp"

#include "nu/assets/skinning.hpp"

#include <array>
#include <span>
#include <vector>

namespace nine {

/// Where the parts of her are that can be hit, and those she hits with (world), as posed in the last tick.
struct QueenBody {
    struct Part {
        nu::Vec3 a{0.0f};
        nu::Vec3 b{0.0f};
        float radius = 1.0f;
    };
    std::array<nu::Vec3, kQueenEyes> eyes{};
    std::vector<Part> parts;
    std::array<std::array<nu::Vec3, 2>, 2> scythes{}; ///< Left, right: wrist and point.
    nu::Vec3 chest{0.0f};
    nu::Vec3 mouth{0.0f};
};

/// Poses Velmora: her clips with a scythe brought to bear on its mark, her head on him, and her burst eyes.
class VelmoraRig {
public:
    void load(const nu::Skeleton& skeleton, std::span<const nu::AnimationClip> clips);
    [[nodiscard]] bool usable() const { return usable_; }
    /// `pose` holds the clip; `root` is where she stands; `gaze` how far her head has turned (yaw, pitch), kept from tick to tick.
    void bend(const Enemy& e, const nu::Skeleton& skeleton, const nu::Mat4& root, nu::Vec2& gaze, float dt, nu::Pose& pose, nu::Pose& layer) const;
    /// Where a blow at `want` (her space) really lands: her arms go only so far.
    [[nodiscard]] nu::Vec3 lands(QueenMove move, bool left, const nu::Vec3& want) const;
    /// The way the point of her scythe takes across the room (her space), at `share` 0..1 of it.
    [[nodiscard]] nu::Vec3 sweepAt(bool left, const nu::Vec3& mark, float share) const;
    [[nodiscard]] QueenBody body(const nu::Mat4& root, std::span<const nu::Mat4> globals) const;

private:
    static constexpr size_t kSweepSteps = 13;
    struct Reach {
        nu::Vec3 shoulder{0.0f};
        nu::Vec3 tip{0.0f};
    };
    struct Arm {
        int upper = -1;
        int thorax = -1; ///< What it hangs on.
        int fore = -1;
        int blade = -1;
        std::array<Reach, 4> blows{}; ///< Slam, sweep, pierce, crush: as each lands.
        std::array<nu::Vec3, kSweepSteps> sweep{};
    };
    [[nodiscard]] const Reach& reach(QueenMove move, bool left) const;
    [[nodiscard]] static nu::Vec3 tipOf(const nu::Mat4& blade, bool left);

    std::array<Arm, 2> arms_{};
    std::array<std::vector<float>, kQueenEyes> eyeMask_{};
    std::array<int, kQueenEyes> eyes_{};
    const nu::AnimationClip* burst_ = nullptr;
    const nu::AnimationClip* gone_ = nullptr;
    struct Bone {
        int a = -1;
        int b = -1;
        float radius = 1.0f;
    };
    std::vector<Bone> bones_;
    std::array<int, 3> neck_{-1, -1, -1};
    int thorax_ = -1;
    int jaw_ = -1;
    bool usable_ = false;
};

} // namespace nine
