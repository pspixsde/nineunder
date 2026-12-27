#pragma once

#include "enemy.hpp"

#include "nu/assets/skinning.hpp"

#include <array>
#include <vector>

namespace nine {

/// What one walking sludge's soft parts are doing: they swing in the world, whichever way up it is.
struct SludgeLimbs {
    static constexpr size_t kTentacle = 15; ///< Its joints and the club at the end.
    static constexpr size_t kCords = 16;
    std::array<nu::Vec3, kTentacle> at{}, was{};
    std::array<std::array<nu::Vec3, 2>, kCords> cord{}, cordWas{};
    std::array<nu::Vec3, kCords> held{}; ///< Where the slime under its belly sticks to what it stands on.
    nu::Vec3 swungFrom{0.0f}; ///< The club, as the blow began.
    nu::Vec2 look{0.0f};      ///< Radians its trunk turns to him: yaw, and up off the surface.
    float wobble = 0.0f;
    float wobbleRate = 0.0f;
    float flash = 0.0f;
    bool swinging = false;
    bool ready = false;
};

/// Poses what the clips leave open: the tentacle on its way to him, hanging slime, pads on uneven ground, the trunk that
/// follows him, flesh that shakes when it is hit.
class SludgeRig {
public:
    void load(const nu::Skeleton& skeleton);
    /// Before the palette is made.
    void bend(SludgeLimbs& limbs, const Enemy& e, const EnemyArchetype& arch, nu::Pose& pose, float dt) const;
    /// After it: `root` is where the model stands.
    void hang(SludgeLimbs& limbs, const Enemy& e, const EnemyArchetype& arch, const nu::Skeleton& skeleton, const nu::Pose& pose, const nu::Mat4& root, std::vector<nu::Mat4>& globals,
              std::vector<nu::Mat4>& palette, float dt) const;

private:
    enum class Slime : uint8_t { Rope, Drip, Under };
    struct Cord {
        int upper = -1;
        int lower = -1;
        int parent = -1;
        Slime kind = Slime::Drip;
        nu::Vec3 rest{0.0f, -1.0f, 0.0f};
        std::array<float, 2> length{};
    };
    void tentacle(SludgeLimbs& limbs, const Enemy& e, const EnemyArchetype& arch, const nu::Mat4& root, std::vector<nu::Mat4>& globals, float dt) const;
    void slime(SludgeLimbs& limbs, const Enemy& e, const nu::Pose& pose, const nu::Mat4& root, std::vector<nu::Mat4>& globals, float dt) const;

    std::array<int, SludgeLimbs::kTentacle> tentacle_{};
    std::array<float, SludgeLimbs::kTentacle> spacing_{}; ///< From the joint before.
    std::vector<Cord> cords_;
    std::array<std::vector<int>, 4> pads_{}; ///< fl, fr, hl, hr: ankle and toes.
    std::array<int, 4> knees_{};
    std::vector<int> trunk_, flesh_;
    bool usable_ = false;
};

} // namespace nine
