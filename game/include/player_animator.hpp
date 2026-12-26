#pragma once

#include "cloth_sim.hpp"
#include "fissures.hpp"
#include "player_footing.hpp"

#include "nu/assets/model_asset.hpp"
#include "nu/assets/skinning.hpp"
#include "nu/math/math.hpp"
#include "nu/render/renderer.hpp"

#include <array>
#include <filesystem>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

namespace nine {

/// One-off moves the player model acts out on top of locomotion.
enum class PlayerAction : std::uint8_t { Cast, LavaWave, Dash, Barrier, Ult, Reload, Hit, Knockdown, Bound, Death, Wake, Finisher };

/// The beats of the death clip in seconds (clips.py: death): his steps back, his knees on the ground,
/// his chest on it. He comes to lie kDeathBack metres behind where he stood.
inline constexpr std::array<float, 2> kDeathSteps{0.32f, 0.64f};
inline constexpr float kDeathKnees = 1.02f;
inline constexpr float kDeathDown = 2.52f;
inline constexpr float kDeathBack = 0.55f;
inline constexpr float kKnockBack = 0.25f; ///< The same for one thrown on his back (knockdown.hpp).

struct PlayerAnimInput {
    nu::Vec3 position{0.0f}; ///< Character capsule centre (velocity comes from its change).
    nu::Vec3 aimForward{0.0f, 0.0f, 1.0f}; ///< Flat, normalised: the model turns to face it.
    bool dashing = false;                  ///< He faces dashDir instead of the aim (the finisher too).
    nu::Vec3 dashDir{0.0f};
    bool holdAction = false;               ///< Hitstop: his arms hang in the blow while his legs carry him on.
    bool walking = false;                  ///< He walks instead of running (the vale's cutscene).
    float groundRise = 0.0f;               ///< Dying or knocked down: how much higher the ground is where he comes to lie,
    nu::Vec3 groundUp{0.0f, 1.0f, 0.0f};   ///< and its slope.
    bool airborne = false;                 ///< Nothing under him, and it is not just a step.
    float wade = 0.0f;                     ///< 0..1: how much of his gait is fighting ink.
    float sink = 0.0f;                     ///< Metres the ink has pulled him down.
    bool onGround = true;
};

/// Scoriath's skinned model (models/character/chr_scoriath.glb, built by
/// assets/source/character/chr_scoriath/molten): rock plates over a molten core. He runs facing
/// where he goes; while he attacks, his body stays within reach of the aim and the spine twists the
/// rest (backing away has its own clip). Standing, he holds his ground and only his head follows the
/// camera, until it is far enough round for a stomping turn. On top: an upper-body action layer
/// (full-body when standing), a full-body layer (dash, death, waking) and cloth that swings. 60 Hz sim.
class PlayerAnimator {
public:
    bool load(nu::Renderer& renderer, const std::filesystem::path& path);
    void destroy(nu::Renderer& renderer);
    [[nodiscard]] bool ready() const { return model_.has_value(); }

    /// Back to idle facing `input.aimForward` at `input.position`, actions cleared, pose ready.
    void reset(const PlayerAnimInput& input);
    /// Direction and duration drive the dash. For Wake, duration is the initial hold; for Cast, the
    /// time to the next shot (0 = the usual interval): the claws alternate at that pace.
    void trigger(PlayerAction action, const nu::Vec3& direction = nu::Vec3{0.0f}, float duration = 0.0f);
    /// `name`: FinisherMove::clip.
    void triggerFinisher(std::string_view name);
    void update(float dt, const PlayerAnimInput& input);

    /// Start of every tick: the pose shown so far becomes the one drawing blends from.
    void holdPose();
    /// Drawing shows him `alpha` (0..1) of the way from the held pose to the last updated one. The
    /// queries below answer for the updated pose: add renderOffset() to draw something on him.
    void setRenderAlpha(float alpha);
    [[nodiscard]] nu::Vec3 renderOffset() const { return nu::Vec3{renderTransform_[3]} - nu::Vec3{modelTransform_[3]}; }

    /// Model draws at the pose set by setRenderAlpha() with `rim` and extra `emissive` (hurt flash, ultimate).
    /// The palette they point at stays valid until the next setRenderAlpha().
    /// `emberScale` multiplies the model's emissive map (Scoriath's magma cracks); `boil` 0..1: melt wells over his plates.
    void appendDraws(std::vector<nu::DrawItem>& draws, const nu::Vec4& rim, const nu::Vec3& emissive,
                     float emberScale = 1.0f, float boil = 0.0f) const;
    [[nodiscard]] nu::Mat4 modelTransform() const { return modelTransform_; }
    /// World transforms at the centres of the claws, left then right.
    [[nodiscard]] std::array<nu::Mat4, 2> palms() const;
    /// Where fire breaks out of him (world): two shoulders, three on the upper back, two forearms
    /// and the two claws.
    static constexpr size_t kVentCount = 9;
    [[nodiscard]] std::array<nu::Vec3, kVentCount> vents() const;
    /// Points all over him (world): trunk, head, arms, legs.
    static constexpr size_t kBodyCount = 14;
    [[nodiscard]] std::array<nu::Vec3, kBodyCount> bodyPoints() const;
    /// The open cracks in his rock, all over him: where fire can come out.
    [[nodiscard]] const std::vector<Fissure>& fissures() const { return fissures_; }
    struct Placed {
        nu::Vec3 position{0.0f};
        nu::Vec3 normal{0.0f, 1.0f, 0.0f};
    };
    /// Where a point of his surface is (world): in the updated pose, or as `drawn` this frame.
    [[nodiscard]] Placed onSkin(const SkinPoint& point, bool drawn) const;
    /// What his left hand closes on in the finisher (world).
    [[nodiscard]] nu::Vec3 gripPoint() const;
    /// The finisher came to nothing: back out of its clip.
    void dropFinisher();
    [[nodiscard]] float actionPhase(PlayerAction action) const;
    /// Standing he breaks his fists on the ground, on the run on each other: the two clips share
    /// their timing, so he may change his mind until they land.
    void syncReload(float remaining, float duration);
    [[nodiscard]] bool reloadsOnGround() const { return !reloadRunning_; }
    /// World position of the hand that cast last.
    [[nodiscard]] nu::Vec3 castHandPosition() const;
    /// +1 when the left claw cast last, -1 for the right.
    [[nodiscard]] float castSide() const { return castHand_ == 0 ? 1.0f : -1.0f; }
    /// 1 right after a cast, fading out: drives the hand flash.
    [[nodiscard]] float castFlash() const { return castFlash_; }
    /// True once per foot plant of the run cycle (cleared by the call): heavy-step feedback.
    [[nodiscard]] bool consumeFootfall();
    /// He comes down on his feet. `weight` 0..1: how hard. On the run he staggers on out of it.
    void land(float weight);
    /// True once per leg he tears out of the ink (cleared by the call).
    [[nodiscard]] bool consumePull();
    /// Wading goes in heaves: 1 on average, less while he hangs in the ink, more as he falls forward.
    [[nodiscard]] float wadeSurge() const;
    /// Hip, knee and ankle, left then right (world).
    [[nodiscard]] std::array<std::array<nu::Vec3, 3>, 2> legJoints() const;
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
    /// Running, backing away, walking or wading, on top of standing.
    void sampleGait(nu::Pose& out);
    /// Rotates the spine about a model-space `axis` by `angle` (radians), spread over its joints:
    /// up = the counter-twist, horizontal axes = the weight-shift lean.
    void bendSpine(const nu::Vec3& axis, float angle);
    /// Rotates one joint about a model-space axis, leaving its place alone.
    void bendJoint(int joint, const nu::Vec3& axis, float angle);
    void updateFacing(float dt, const PlayerAnimInput& input, float speed, float moveYaw);
    /// Hip plates and cloth, on top of the finished pose (globals_).
    void swingPlates(float dt);
    void swingCloth(float dt);
    /// Both thighs, both shins and his hips, for the cloth to lie on (world).
    [[nodiscard]] std::array<ClothCapsule, 5> legs() const;
    /// After a cut to another clip: starts from the pose on screen and lets the difference die out.
    void carryOver(float dt);
    [[nodiscard]] nu::Quat modelRotation(int joint) const;

    std::optional<nu::ModelAsset> model_;
    const nu::AnimationClip* idle_ = nullptr;
    const nu::AnimationClip* runFwd_ = nullptr;
    const nu::AnimationClip* runBack_ = nullptr;
    std::vector<std::unique_ptr<nu::AnimationClip>> extra_;
    const nu::AnimationClip* walk_ = nullptr;
    const nu::AnimationClip* wade_ = nullptr;
    const nu::AnimationClip* fall_ = nullptr;
    const nu::AnimationClip* land_ = nullptr;
    float wadeBlend_ = 0.0f; ///< Of the run, how much is wading instead.
    float wadePhase_ = 0.0f;
    float sink_ = 0.0f;
    StepEase stepEase_;
    bool pulled_ = false;
    bool airborne_ = false;
    float airBlend_ = 0.0f;
    float fallTime_ = 0.0f;
    float landTime_ = -1.0f; ///< Into the landing; < 0 when it is over.
    float landWeight_ = 0.0f;
    float walkBlend_ = 0.0f; ///< Of the run, how much is walk instead.
    float walkPhase_ = 0.0f;
    const nu::AnimationClip* stop_ = nullptr;
    std::array<const nu::AnimationClip*, 2> turn_{}; ///< to his left, to his right
    std::vector<float> upperMask_; ///< 1 upper body, 0 legs/hips (per joint).
    std::vector<float> actionMask_; ///< upperMask_ with the legs joining in when standing still.
    std::array<int, 2> hands_{-1, -1};
    std::array<int, 2> feet_{-1, -1}; ///< foot_l, foot_r
    std::vector<std::pair<int, float>> spineTwist_; ///< (joint, share of the counter-twist)
    std::array<std::pair<int, nu::Vec3>, kVentCount - 2> ventJoints_{}; ///< (joint, offset from it)
    std::array<int, kBodyCount> bodyJoints_{};
    std::vector<Fissure> fissures_;
    int neck_ = -1;
    int head_ = -1;

    /// A stone plate hanging on his hip: its lower end is a point with inertia, on a string.
    struct HangingPlate {
        int joint = -1;
        nu::Vec3 bone{0.0f};       ///< Joint to lower end, bind pose.
        nu::Vec3 tip{0.0f};        ///< World.
        nu::Vec3 velocity{0.0f};
    };
    std::vector<HangingPlate> plates_; ///< Parents first.
    ClothSim cloth_;
    int pelvis_ = -1;
    std::array<std::array<int, 3>, 2> legs_{}; ///< (hip, knee, ankle) joints per side.
    nu::Pose shown_;                ///< Last pose before the cloth.
    std::vector<nu::Quat> carry_;   ///< Per joint: what the last cut would have jumped.
    float carryTime_ = -1.0f;       ///< Since that cut; < 0 when it has died out.
    bool cut_ = false;              ///< A clip was replaced outright this tick.
    bool platesSettled_ = false;    ///< False after a reset: tips start where the pose puts them.

    ActionLayer upper_;
    ActionLayer full_;
    float idleTime_ = 0.0f;
    float runPhase_ = 0.0f;   ///< 0..1, shared by the run clips.
    float moveBlend_ = 0.0f;  ///< 0 idle .. 1 running.
    float yaw_ = 0.0f;        ///< Where the body faces, smoothed.
    float twist_ = 0.0f;      ///< Spine turn from the body to the aim.
    float look_ = 0.0f;       ///< Head turn on top of it.
    float aimTime_ = 0.0f;    ///< Seconds he keeps his body turned to the aim after an attack.
    float backBlend_ = 0.0f;  ///< 0 running forward .. 1 backing away.
    float runTime_ = 0.0f;    ///< Seconds at speed: only a real run needs a braking stop.
    float stopTime_ = -1.0f;  ///< Into the stop clip; < 0 when it is not playing.
    float turnTime_ = -1.0f;  ///< 0..1 through a standing turn; < 0 when he holds still.
    float turnFrom_ = 0.0f;
    float turnAngle_ = 0.0f;
    size_t castHand_ = 0;     ///< Index into hands_ of the claw that cast last.
    float dashYaw_ = 0.0f;    ///< He faces his dash while the dash clip plays.
    float wakeHold_ = 0.0f;   ///< Intro: seconds left lying down before the wake-up plays.
    bool reloadRunning_ = false; ///< The reload that plays is the one for the run.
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
    std::vector<nu::Mat4> heldPalette_;
    std::vector<nu::Mat4> renderPalette_;
    nu::Mat4 heldTransform_{1.0f};
    nu::Mat4 renderTransform_{1.0f};
};

} // namespace nine
