#pragma once

#include "nu/assets/model_asset.hpp"
#include "nu/assets/skinning.hpp"
#include "nu/math/math.hpp"
#include "nu/render/renderer.hpp"

#include <array>
#include <filesystem>
#include <optional>
#include <vector>

namespace nine {

/// One-off moves the player model acts out on top of locomotion.
enum class PlayerAction : std::uint8_t { Cast, LavaWave, Dash, Barrier, Ult, Reload, Hit, Death, Wake };

struct PlayerAnimInput {
    nu::Vec3 position{0.0f}; ///< Character capsule centre (velocity comes from its change).
    nu::Vec3 aimForward{0.0f, 0.0f, 1.0f}; ///< Flat, normalised: the model turns to face it.
    bool dashing = false;                  ///< He faces dashDir instead of the aim.
    nu::Vec3 dashDir{0.0f};
};

/// Scoriath's skinned model (models/character/chr_scoriath.glb, Quaternius UAL rig): idle and a
/// forward run whose legs turn toward the move direction while the spine twists back to the aim
/// (the run reversed for backpedalling), an upper-body action layer (full-body when standing), a
/// full-body layer for dash, death and the intro wake-up, and smoothed facing. 60 Hz sim.
class PlayerAnimator {
public:
    bool load(nu::Renderer& renderer, const std::filesystem::path& path);
    void destroy(nu::Renderer& renderer);
    [[nodiscard]] bool ready() const { return model_.has_value(); }

    /// Back to idle facing `input.aimForward` at `input.position`, actions cleared, pose ready.
    void reset(const PlayerAnimInput& input);
    /// Direction and duration drive the dash. For Wake, duration is the initial hold.
    void trigger(PlayerAction action, const nu::Vec3& direction = nu::Vec3{0.0f}, float duration = 0.0f);
    void update(float dt, const PlayerAnimInput& input);

    /// Model draws at the last updated pose with `rim` and extra `emissive` (hurt flash, ultimate).
    /// The palette they point at stays valid until the next update().
    /// `emberScale` multiplies the model's emissive map (Scoriath's magma cracks).
    void appendDraws(std::vector<nu::DrawItem>& draws, const nu::Vec4& rim, const nu::Vec3& emissive,
                     float emberScale = 1.0f) const;
    [[nodiscard]] nu::Mat4 modelTransform() const { return modelTransform_; }
    /// World transforms at the centres of the claws, left then right.
    [[nodiscard]] std::array<nu::Mat4, 2> palms() const;
    [[nodiscard]] float actionPhase(PlayerAction action) const;
    void syncReload(float remaining, float duration);
    /// World position of the casting (left) hand.
    [[nodiscard]] nu::Vec3 castHandPosition() const;
    /// 1 right after a cast, fading out: drives the hand flash.
    [[nodiscard]] float castFlash() const { return castFlash_; }
    /// True once per foot plant of the run cycle (cleared by the call): heavy-step feedback.
    [[nodiscard]] bool consumeFootfall();
    /// Ground point under the foot of the last footfall (the model's feet height).
    [[nodiscard]] nu::Vec3 footfallPosition() const;

private:
    struct ActionLayer {
        nu::AnimationPlayer player;
        bool active = false;
        bool hold = false;  ///< Keep the last frame (death).
        float age = 0.0f;   ///< Seconds since the layer became active (fade-in).
        float weight = 0.0f;
        float strength = 1.0f; ///< Max weight (hit reactions sit at 0.7).
        PlayerAction action = PlayerAction::Cast;
    };

    const nu::AnimationClip* clip(const char* name) const;
    void startLayer(ActionLayer& layer, PlayerAction action, const nu::AnimationClip* clip, float speed,
                    float startTime, bool hold, float strength);
    static void updateLayer(ActionLayer& layer, float dt);
    void sampleLocomotion(nu::Pose& out);
    /// Rotates the spine about a model-space `axis` by `angle` (radians), spread over its joints:
    /// up = the counter-twist, horizontal axes = the weight-shift lean.
    void bendSpine(const nu::Vec3& axis, float angle);
    [[nodiscard]] nu::Quat modelRotation(int joint) const;

    std::optional<nu::ModelAsset> model_;
    const nu::AnimationClip* idle_ = nullptr;
    const nu::AnimationClip* runFwd_ = nullptr;
    std::vector<float> upperMask_; ///< 1 upper body, 0 legs/hips (per joint).
    std::vector<float> actionMask_; ///< upperMask_ with the legs joining in when standing still.
    std::array<int, 2> hands_{-1, -1};
    std::array<int, 2> feet_{-1, -1}; ///< foot_l, foot_r
    std::vector<std::pair<int, float>> spineTwist_; ///< (joint, share of the counter-twist)

    ActionLayer upper_;
    ActionLayer full_;
    float idleTime_ = 0.0f;
    float runPhase_ = 0.0f;   ///< 0..1, shared by the run clips.
    float moveBlend_ = 0.0f;  ///< 0 idle .. 1 running.
    nu::Vec2 moveDir_{0.0f, 1.0f}; ///< Smoothed local move direction (x right, y forward).
    float yaw_ = 0.0f;        ///< Facing (aim), smoothed.
    float legYaw_ = 0.0f;     ///< Legs' turn away from the aim toward the move direction.
    float backBlend_ = 0.0f;  ///< 0 running forward .. 1 backpedalling.
    float dashYaw_ = 0.0f;    ///< He faces his dash while the dash clip plays.
    float wakeHold_ = 0.0f;   ///< Intro: seconds left lying down before the wake-up plays.
    bool footfall_ = false;
    int footfallFoot_ = 0; ///< 0 left, 1 right
    nu::Vec3 lastVelocity_{0.0f};
    nu::Vec3 accel_{0.0f}; ///< Smoothed ground acceleration (weight shift).
    float castFlash_ = 0.0f;
    bool dead_ = false;
    nu::Vec3 lastPosition_{0.0f};

    nu::Pose pose_;
    nu::Pose scratch_;
    nu::Pose scratch2_;
    std::vector<nu::Mat4> globals_;
    std::vector<nu::Mat4> palette_;
    nu::Mat4 modelTransform_{1.0f};
};

} // namespace nine
