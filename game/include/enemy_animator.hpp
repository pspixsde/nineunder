#pragma once

#include "enemy_clips.hpp"
#include "finisher.hpp"
#include "sludge_rig.hpp"
#include "velmora_rig.hpp"
#include "tuning.hpp"

#include "nu/assets/model_asset.hpp"
#include "nu/assets/skinning.hpp"

#include <array>
#include <optional>
#include <string_view>
#include <vector>

namespace nine {

struct EnemyPoseState {
    nu::AnimationPlayer movement;
    nu::Pose pose, layer;
    std::vector<nu::Mat4> globals, palette;
    nu::Mat4 root{1.0f};
    std::vector<nu::Mat4> heldPalette, renderPalette; ///< See PlayerAnimator::holdPose / setRenderAlpha.
    nu::Mat4 heldRoot{1.0f};
    nu::Mat4 renderRoot{1.0f};
    nu::Vec3 lastPosition{0.0f};
    float yaw = 0.0f;
    bool mirrored = false;
    const FinisherMove* move = &kImpFinisher; ///< The finisher that fits it...
    int anchor = -1;    ///< ...and the joint he holds it by, -1: none.
    float pace = 0.0f;  ///< Hellhound, Brute: its speed, without the jolts of a shove.
    float lean = 0.0f;  ///< Hellhound: radians into the bend (+ to its left)...
    float slope = 0.0f; ///< ...nose up on a ramp...
    float swing = 0.0f; ///< ...and its turn rate, eased, for the spine.
    float stepYaw = 0.0f; ///< Imp hips relative to its aim during diagonal steps.
    float stridePhase = 0.0f;
    float sink = 0.0f;
    bool finishing = false;  ///< Playing `finished`.
    nu::Vec3 pin{0.0f};      ///< Shift that keeps its throat in his hand.
    bool coffinTurned = false; ///< Brute: a slam has left his coffin on its other side.
    std::string_view playing; ///< The clip on screen, and whether it loops.
    bool looping = false;
    nu::Pose carry;          ///< The pose that the last cut left behind...
    float carryLeft = 0.0f;  ///< ...how long it still shows through, seconds...
    float carryTime = 1.0f;  ///< ...of how many.
    float axeAway = 0.0f;    ///< Warden, throwing: 1 while his axe is stuck in the stone, then down to 0 as it comes back to his hand...
    nu::Mat4 axeStands{1.0f}; ///< ...from there (world).
    SludgeLimbs limbs;        ///< Walking sludge.
    nu::Vec2 gaze{0.0f};      ///< Velmora: how far her head has turned.
};

class EnemyAnimator {
public:
    void load(nu::Renderer& renderer, const EnemyArchetypes& types);
    void destroy(nu::Renderer& renderer);
    void reset() { poses_.clear(); }
    void update(float dt, std::span<const Enemy> enemies, const Tuning& tuning);
    /// A swarmer's body has sunk out of sight: its index may go to another, whose pose starts afresh.
    [[nodiscard]] bool gone(size_t index) const { return index >= poses_.size() || poses_[index].sink >= 1.0f; }
    void forget(size_t index);
    /// Start of every tick / before drawing: as PlayerAnimator.
    void holdPoses();
    void setRenderAlpha(float alpha);
    /// From where the enemy is to where it is drawn.
    [[nodiscard]] nu::Vec3 renderOffset(size_t index) const;
    /// Finisher: moves the victim so that what he holds it by (FinisherMove::anchor) lies at `grip` (world), `weight` 0..1 of the way per axis.
    void pinVictim(size_t index, const nu::Vec3& grip, const nu::Vec3& weight);
    /// Where the finisher's claw goes into it (world, FinisherMove::core).
    [[nodiscard]] nu::Vec3 core(size_t index) const;
    /// An Imp's lips as posed now (world).
    [[nodiscard]] nu::Vec3 mouth(size_t index) const;
    /// The glass of a Warden's lantern as posed now (world), once he has been posed.
    [[nodiscard]] std::optional<nu::Vec3> lantern(size_t index) const;
    /// The lantern as it is drawn this frame: the ring is at its origin, the cage hangs down its -y.
    [[nodiscard]] std::optional<nu::Mat4> lanternFrame(size_t index) const;
    /// The head of a Warden's axe (world), `seconds` into one of his clips, with him at `feet`.
    [[nodiscard]] std::optional<std::array<nu::Vec3, 2>> axeEdge(const Enemy& warden, std::string_view clip, float seconds, const nu::Vec3& feet,
                                                  const EnemyArchetype& arch) const;
    /// The fist a Warden throws with (world), as updated or as `drawn`, and the lowest point of his axe's edge.
    [[nodiscard]] std::optional<nu::Vec3> throwingHand(size_t index, bool drawn) const;
    [[nodiscard]] std::optional<nu::Vec3> axeBite(size_t index) const;
    /// Where a chain lies in his axe (den_chains.hpp).
    [[nodiscard]] std::optional<nu::Vec3> axeNotch(size_t index) const;
    /// Velmora: what of her can be hit and hits, as posed now...
    [[nodiscard]] QueenBody queenBody(size_t index) const;
    /// ...where one of her blows at `want` (her space) lands, and the way her sweep takes.
    [[nodiscard]] nu::Vec3 queenLands(QueenMove move, bool left, const nu::Vec3& want) const;
    [[nodiscard]] nu::Vec3 queenSweep(bool left, const nu::Vec3& mark, float share) const;
    /// Points all over a Warden, for the fire on him.
    [[nodiscard]] std::vector<nu::Vec3> embers(size_t index) const;
    /// A point in a creature as posed now (world); `pick` 0..1 goes over all its joints, but for what it carries.
    [[nodiscard]] nu::Vec3 bodyPoint(size_t index, EnemyType type, float pick) const;
    /// How long the clip it is dying with takes.
    [[nodiscard]] float fallSeconds(const Enemy& e) const;
    [[nodiscard]] nu::Vec3 spitOrigin(const nu::Vec3& feet, float yaw) const;
    bool appendDraws(std::vector<nu::DrawItem>& draws, size_t index, const Enemy& enemy,
                     const Tuning& tuning) const;
    bool appendMarker(std::vector<nu::DrawItem>& draws, EnemyType type, const nu::Vec3& feet,
                      float yaw, bool selected, bool mirrored = false) const;

private:
    void poseQueen(EnemyPoseState& state, const Enemy& e, float dt) const;
    /// While he throws the snare his axe stays where he drove it in, whatever his hand does.
    void leaveAxe(EnemyPoseState& state, const Enemy& e, const nu::Skeleton& skeleton, float dt) const;
    struct Creature {
        std::optional<nu::ModelAsset> model;
        std::vector<nu::AnimationClip> moves; ///< From its `_moves` file (clip_file.hpp).
        std::vector<float> hitMask;
        std::vector<float> slamMask; ///< Brute, while the coffin leads: a hit shakes only his head and the arm that is free.
        std::vector<int> spine, neck; ///< Hellhound, Brute: what it bends into a turn, what it looks with.
        std::vector<nu::Mat4> idle;
        float markerScale = 1.0f;
        int anchor = -1; ///< FinisherMove::anchorJoint
        int coffin = -1; ///< Brute.
        float fall = 0.0f;

        [[nodiscard]] const nu::AnimationClip* clip(std::string_view name) const;
    };
    // The mirrored twin has his own skeleton and clips, but shares the Warden archetype.
    static constexpr size_t kTwin = static_cast<size_t>(EnemyType::Count);
    std::array<Creature, kTwin + 1> creatures_{};
    // Same indices as enemies_. Only resize during update, before handing spans to the renderer.
    std::vector<EnemyPoseState> poses_;
    nu::Vec3 mouth_{0.0f, 1.25f, 0.0f};
    int impWaist_ = -1; ///< First spine joint above the pelvis.
    int impJaw_ = -1;
    int wardenLantern_ = -1;       ///< The twins' joints are in the same order.
    int wardenAxe_ = -1;
    int wardenHand_ = -1;          ///< The one that holds it.
    std::vector<int> wardenBody_;
    std::array<int, kNestHoles> nestHoles_{};
    SludgeRig sludgeRig_;
    VelmoraRig velmoraRig_;
    float time_ = 0.0f;
};

} // namespace nine
