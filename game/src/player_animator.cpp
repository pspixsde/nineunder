#include "player_animator.hpp"

#include "clip_file.hpp"

#include "finisher.hpp"
#include "game_math.hpp"
#include "kit_math.hpp"
#include "knockdown.hpp"
#include "player_body.hpp"

#include "nu/core/log.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <string_view>

namespace nine {
namespace {

constexpr float kPi = 3.14159265f;
constexpr float kModelScale = 1.0f;    // chr_scoriath is authored in metres
constexpr float kFootOffset = kPlayerFootOffset;
// Authored in assets/source/character/chr_scoriath/molten/clips.py (numbers in clips.json).
constexpr float kRunClipSpeed = 7.0f;  // run_fwd ground speed at 1x, m/s
constexpr float kBackClipSpeed = 4.6f; // run_back
constexpr float kWalkClipSpeed = 1.5f; // walk
constexpr float kWadeClipSpeed = 2.4f; // wade (moves.py): the feet are under the ink, they need not match
constexpr std::array<float, 2> kWalkPlants{0.04f, 0.54f}; // the heel lands a little earlier
constexpr std::array<float, 2> kWadePlants{0.06f, 0.56f};
constexpr std::array<float, 2> kWadePulls{0.14f, 0.64f}; // right, left leg comes out of the ink
constexpr std::array<float, 2> kRunPlants{0.06f, 0.44f}; // left, right foot plants, phase of run_fwd
constexpr std::array<float, 2> kBackPlants{0.05f, 0.55f};
constexpr float kCastStep = 0.32f;     // cast / cast_r: by then the other claw is drawn back
constexpr float kTurnClipAngle = 1.2217f; // turn_l / turn_r carry him 70 degrees

// Facing. A heavy body: it swings round, never snaps.
constexpr float kRunTurnRate = 7.0f;   // 1/s, exponential, toward the run direction
constexpr float kAimTurnRate = 10.0f;  // ... toward the aim while attacking
constexpr float kMaxTurnSpeed = 9.5f;  // rad/s
constexpr float kAimHold = 0.9f;       // seconds an attack keeps him turned to the aim
constexpr float kMaxAimLegYaw = 1.22f; // 70 deg: attacking on the run, the legs turn this far off the aim
constexpr float kMaxBackLegYaw = 0.8f;
constexpr float kBackAngle = 1.95f;    // moving further off the aim than this while attacking: back away
constexpr float kMaxTwist = 1.25f;     // spine, radians
constexpr float kMaxLook = 0.85f;      // head, on top of the spine
constexpr float kTurnStart = 1.05f;    // standing: 60 deg between body and camera before he turns
constexpr float kTurnTime = 0.62f;

// Weight shift (v0.13, PLAYTEST #10): the chest leans toward his ground acceleration: forward
// as he sets off, back as he stops, into a turn.
constexpr float kLeanPerAccel = 0.0065f; // radians per m/s^2
constexpr float kMaxLean = 0.2f;         // ~11 deg
constexpr float kAccelSmoothing = 7.0f;  // 1/s: the acceleration is noisy at 60 Hz
constexpr float kLayerFadeIn = 0.10f;
constexpr float kLayerFadeOut = 0.28f;

/// Joints that act out upper-body moves (others keep running). Names are prefixes, so the
/// finger chains and the half-joints (upperarm_h_*, lowerarm_h_*) follow their limbs.
struct MaskEntry {
    std::string_view prefix;
    float weight;
};
constexpr MaskEntry kUpperBody[] = {
    {"spine_01", 0.3f}, {"spine_02", 0.6f}, {"spine_03", 1.0f}, {"neck_01", 1.0f}, {"Head", 1.0f},
    {"clavicle_", 1.0f}, {"upperarm_", 1.0f}, {"lowerarm_", 1.0f}, {"hand_", 1.0f},
    {"thumb_", 1.0f}, {"index_", 1.0f}, {"middle_", 1.0f}, {"ring_", 1.0f},
};
/// The counter-twist that keeps his chest on the aim while his legs run elsewhere (also the
/// weight-shift lean).
constexpr MaskEntry kSpineTwist[] = {{"spine_01", 0.3f}, {"spine_02", 0.3f}, {"spine_03", 0.4f}};

float wrapAngle(float a) {
    while (a > kPi) {
        a -= 2.0f * kPi;
    }
    while (a < -kPi) {
        a += 2.0f * kPi;
    }
    return a;
}

float smooth01(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

nu::Quat rotationOf(const nu::Mat4& m) {
    return glm::normalize(glm::quat_cast(nu::Mat3{m}));
}

/// Shortest rotation taking unit vector `a` to unit vector `b` (never opposite here).
nu::Quat between(const nu::Vec3& a, const nu::Vec3& b) {
    const nu::Vec3 c = glm::cross(a, b);
    return glm::normalize(nu::Quat{std::max(1.0f + glm::dot(a, b), 1.0e-4f), c.x, c.y, c.z});
}

float approach(float current, float target, float rate, float dt) {
    return current + (target - current) * (1.0f - std::exp(-rate * dt));
}

} // namespace

bool PlayerAnimator::load(nu::Renderer& renderer, const std::filesystem::path& path) {
    if (!std::filesystem::exists(path)) {
        NU_LOG_WARN("Player model not found: {} (drawing the capsule)", path.string());
        return false;
    }
    fissures_.clear();
    model_ = nu::ModelAsset::load(renderer, path, [this](const nu::GltfSceneData& scene) {
        for (const nu::GltfMeshData& mesh : scene.meshes) {
            auto found = findFissures(mesh.vertices, mesh.skin, scene.skeleton);
            std::move(found.begin(), found.end(), std::back_inserter(fissures_));
        }
    });
    if (!model_ || !model_->skinned()) {
        NU_LOG_WARN("Player model {} is missing or has no skin (drawing the capsule)", path.string());
        destroy(renderer);
        return false;
    }
    NU_LOG_INFO("Player model: {} open cracks to burn from", fissures_.size());
    idle_ = clip("idle");
    runFwd_ = clip("run_fwd");
    runBack_ = clip("run_back");
    stop_ = clip("stop");
    turn_ = {clip("turn_l"), clip("turn_r")};
    extra_.clear();
    for (const char* file : {"walk", "death", "moves"}) {
        for (nu::AnimationClip& found : loadClipFile(path, file, model_->skeleton())) {
            extra_.push_back(std::make_unique<nu::AnimationClip>(std::move(found)));
        }
    }
    walk_ = clip("walk");
    wade_ = clip("wade");
    fall_ = clip("fall");
    land_ = clip("land");
    if (!idle_ || !runFwd_ || runFwd_->duration <= 0.0f) {
        NU_LOG_WARN("Player model {} lacks idle/run_fwd clips (drawing the capsule)", path.string());
        destroy(renderer);
        return false;
    }

    const nu::Skeleton& skeleton = model_->skeleton();
    upperMask_.assign(skeleton.joints.size(), 0.0f);
    spineTwist_.clear();
    for (size_t j = 0; j < skeleton.joints.size(); ++j) {
        const std::string& name = skeleton.joints[j].name;
        for (const MaskEntry& entry : kUpperBody) {
            if (name.starts_with(entry.prefix)) {
                upperMask_[j] = entry.weight;
            }
        }
    }
    for (const MaskEntry& entry : kSpineTwist) {
        if (const int j = skeleton.find(entry.prefix); j >= 0) {
            spineTwist_.emplace_back(j, entry.weight);
        }
    }
    actionMask_ = upperMask_;
    hands_ = {skeleton.find("hand_l"), skeleton.find("hand_r")};
    feet_ = {skeleton.find("foot_l"), skeleton.find("foot_r")};
    neck_ = skeleton.find("neck_01");
    head_ = skeleton.find("Head");
    ventJoints_ = {{{skeleton.find("clavicle_l"), {0.34f, 0.18f, -0.08f}},
                    {skeleton.find("clavicle_r"), {-0.34f, 0.18f, -0.08f}},
                    {skeleton.find("spine_03"), {0.0f, 0.24f, -0.24f}},
                    {skeleton.find("spine_03"), {0.20f, 0.06f, -0.26f}},
                    {skeleton.find("spine_03"), {-0.20f, 0.06f, -0.26f}},
                    {skeleton.find("lowerarm_l"), {0.12f, -0.06f, -0.06f}},
                    {skeleton.find("lowerarm_r"), {-0.12f, -0.06f, -0.06f}}}};
    constexpr std::array<const char*, kBodyCount> kBody{"pelvis",     "spine_02",   "spine_03", "Head",   "upperarm_l", "upperarm_r", "lowerarm_l",
                                                        "lowerarm_r", "hand_l",     "hand_r",   "thigh_l", "thigh_r",   "calf_l",     "calf_r"};
    std::transform(kBody.begin(), kBody.end(), bodyJoints_.begin(), [&](const char* name) { return skeleton.find(name); });
    pelvis_ = skeleton.find("pelvis");
    legs_ = {{{skeleton.find("thigh_l"), skeleton.find("calf_l"), skeleton.find("foot_l")},
              {skeleton.find("thigh_r"), skeleton.find("calf_r"), skeleton.find("foot_r")}}};

    plates_.clear();
    for (const int j : skeleton.order) {
        if (!skeleton.joints[static_cast<size_t>(j)].name.starts_with("tasset_")) {
            continue;
        }
        HangingPlate plate;
        plate.joint = j;
        plate.bone = nu::Vec3{skeleton.joints[static_cast<size_t>(j)].name.starts_with("tasset_l") ? 0.08f : -0.08f, -0.21f, 0.0f};
        for (const nu::SkeletonJoint& child : skeleton.joints) {
            if (child.parent == j) {
                plate.bone = child.rest.translation;
            }
        }
        plates_.push_back(plate);
    }
    cloth_.load(skeleton);
    return true;
}

void PlayerAnimator::destroy(nu::Renderer& renderer) {
    if (model_) {
        model_->destroy(renderer);
        model_.reset();
    }
    idle_ = runFwd_ = runBack_ = stop_ = walk_ = wade_ = fall_ = land_ = nullptr;
    extra_.clear();
    turn_ = {};
    plates_.clear();
    cloth_ = ClothSim{};
    palette_.clear();
    globals_.clear();
}

const nu::AnimationClip* PlayerAnimator::clip(const char* name) const {
    // A file beside the model is newer than the model.
    const auto found = std::find_if(extra_.begin(), extra_.end(), [&](const auto& c) { return c->name == name; });
    return found != extra_.end() ? found->get() : model_ ? model_->findAnimation(name) : nullptr;
}

void PlayerAnimator::reset(const PlayerAnimInput& input) {
    upper_ = ActionLayer{};
    full_ = ActionLayer{};
    idleTime_ = 0.0f;
    runPhase_ = 0.0f;
    moveBlend_ = 0.0f;
    castFlash_ = 0.0f;
    dead_ = false;
    twist_ = 0.0f;
    look_ = 0.0f;
    aimTime_ = 0.0f;
    backBlend_ = 0.0f;
    walkBlend_ = 0.0f;
    walkPhase_ = 0.0f;
    wadeBlend_ = 0.0f;
    wadePhase_ = 0.0f;
    sink_ = 0.0f;
    stepEase_.reset();
    pulled_ = false;
    airborne_ = false;
    airBlend_ = 0.0f;
    landTime_ = -1.0f;
    runTime_ = 0.0f;
    stopTime_ = -1.0f;
    turnTime_ = -1.0f;
    castHand_ = 0;
    platesSettled_ = false;
    cloth_.reset();
    cut_ = false;
    carryTime_ = -1.0f;
    shown_.clear();
    wakeHold_ = 0.0f;
    footfall_ = false;
    footfallFoot_ = 0;
    lastVelocity_ = nu::Vec3{0.0f};
    accel_ = nu::Vec3{0.0f};
    yaw_ = std::atan2(input.aimForward.x, input.aimForward.z);
    lastPosition_ = input.position;
    update(0.0f, input);
}

void PlayerAnimator::startLayer(ActionLayer& layer, PlayerAction action, const nu::AnimationClip* clip, float speed,
                                float startTime, bool hold, float strength) {
    if (!clip) {
        return;
    }
    // Casts are made to follow each other. Any other action cuts in and carryOver() smooths the cut;
    // from rest, the layer itself fades in over the base.
    const bool again = layer.active && layer.action == PlayerAction::Cast && action == PlayerAction::Cast;
    cut_ = cut_ || (layer.active && !again);
    layer.player.play(clip, again ? 0.1f : 0.0f, false, speed, startTime);
    if (!layer.active) {
        layer.age = 0.0f;
    }
    layer.active = true;
    layer.hold = hold;
    layer.strength = strength;
    layer.action = action;
}

void PlayerAnimator::trigger(PlayerAction action, const nu::Vec3& direction, float duration) {
    if (!ready() || (dead_ && action != PlayerAction::Death)) {
        return;
    }
    if (action == PlayerAction::Cast || action == PlayerAction::LavaWave || action == PlayerAction::Barrier) {
        aimTime_ = kAimHold;
    }
    switch (action) {
    case PlayerAction::Cast: {
        // Shots still fire and flash while a two-handed gesture owns the torso.
        castFlash_ = 1.0f;
        if (upper_.active && (upper_.action == PlayerAction::LavaWave || upper_.action == PlayerAction::Barrier)) {
            return;
        }
        // The claws take turns. Each cast ends with the other one drawn back, so at any rate of fire
        // the next one carries straight on.
        castHand_ = upper_.active && upper_.action == PlayerAction::Cast ? 1 - castHand_ : 0;
        const float speed = duration > 0.0f ? std::clamp(kCastStep / duration, 1.0f, 2.7f) : 1.0f;
        startLayer(upper_, action, clip(castHand_ == 0 ? "cast" : "cast_r"), speed, 0.0f, false, 1.0f);
        break;
    }
    case PlayerAction::LavaWave:
        startLayer(upper_, action, clip("lava_wave"), 1.0f, 0.0f, false, 1.0f);
        break;
    case PlayerAction::Barrier:
        startLayer(upper_, action, clip("barrier"), 1.0f, 0.0f, false, 1.0f);
        break;
    case PlayerAction::Ult:
        startLayer(upper_, action, clip("ult"), 1.0f, 0.0f, false, 1.0f);
        break;
    case PlayerAction::Reload:
        syncReload(duration, duration);
        break;
    case PlayerAction::Hit:
        // Flinches never cut an attack short.
        if (!upper_.active || upper_.action == PlayerAction::Hit) {
            startLayer(upper_, action, clip("hit"), 1.0f, 0.0f, false, 0.8f);
        }
        break;
    case PlayerAction::Knockdown:
        // Off his feet, on his back, and up again. The boot leaves no time to fade into it.
        upper_.active = false;
        yaw_ = std::atan2(-direction.x, -direction.z);
        runTime_ = 0.0f;
        stopTime_ = turnTime_ = -1.0f;
        if (const nu::AnimationClip* c = clip("knockdown")) {
            startLayer(full_, action, c, 1.0f, 0.0f, false, 1.0f);
            full_.age = 0.6f * kLayerFadeIn;
        }
        break;
    case PlayerAction::Bound: // the chains slam his arms to his body
        upper_.active = false;
        runTime_ = 0.0f;
        stopTime_ = turnTime_ = -1.0f;
        if (const nu::AnimationClip* c = clip("snared")) {
            startLayer(full_, action, c, 1.0f, 0.0f, false, 1.0f);
            full_.age = 0.45f * kLayerFadeIn;
        }
        break;
    case PlayerAction::Dash:
        // One lunge clip, timed to the sprint (plus a short recovery): he faces the dash while
        // it lasts (PlayerAnimInput::dashing), then turns back to the aim.
        if (glm::dot(direction, direction) > 1.0e-6f) {
            dashYaw_ = std::atan2(direction.x, direction.z);
        } else {
            dashYaw_ = yaw_;
        }
        if (const nu::AnimationClip* c = clip("dash_fwd")) {
            const float speed = duration > 0.05f ? std::clamp(c->duration / (duration + 0.2f), 0.8f, 2.5f) : 1.6f;
            startLayer(full_, action, c, speed, 0.0f, false, 1.0f);
        }
        break;
    case PlayerAction::Finisher:
        triggerFinisher(kImpFinisher.clip);
        break;
    case PlayerAction::Death:
        dead_ = true;
        upper_.active = false;
        startLayer(full_, action, clip("death"), 1.0f, 0.0f, true, 1.0f);
        break;
    case PlayerAction::Wake: // the intro: lying on the shore -> up on one knee -> standing
        upper_.active = false;
        startLayer(full_, action, clip("wake"), 1.0f, 0.0f, false, 1.0f);
        full_.weight = full_.active ? 1.0f : 0.0f; // already lying there on the first frame
        full_.age = kLayerFadeIn;
        wakeHold_ = std::max(0.0f, duration);
        // He was standing until now: his clothes have to settle on him lying down, not fall there.
        cloth_.reset();
        platesSettled_ = false;
        break;
    }
}

void PlayerAnimator::updateLayer(ActionLayer& layer, float dt) {
    if (!layer.active) {
        layer.weight = std::max(0.0f, layer.weight - dt / kLayerFadeOut);
        return;
    }
    layer.player.update(dt);
    layer.age += dt;
    const nu::AnimationClip* c = layer.player.clip();
    const float remaining = c ? std::max(0.0f, c->duration - layer.player.time()) : 0.0f;
    float w = layer.strength * smooth01(layer.age / kLayerFadeIn);
    if (!layer.hold) {
        w = std::min(w, layer.strength * smooth01(remaining / (kLayerFadeOut * std::max(layer.player.speed(), 0.1f))));
        if (layer.player.finished()) {
            layer.active = false;
        }
    }
    layer.weight = w;
}

void PlayerAnimator::sampleLocomotion(nu::Pose& out) {
    const nu::Skeleton& skeleton = model_->skeleton();
    nu::sampleClip(skeleton, *idle_, idleTime_, true, out);
    if (stopTime_ >= 0.0f) {
        nu::sampleClip(skeleton, *stop_, stopTime_, false, scratch_);
        nu::blendPoses(out, scratch_, smooth01((stop_->duration - stopTime_) / 0.25f), out);
    }
    if (turnTime_ >= 0.0f) {
        if (const nu::AnimationClip* turn = turn_[turnAngle_ > 0.0f ? 0 : 1]) {
            nu::sampleClip(skeleton, *turn, turnTime_ * turn->duration, false, scratch_);
            nu::blendPoses(out, scratch_, std::min(1.0f, std::abs(turnAngle_) / kTurnClipAngle), out);
        }
    }
    if (moveBlend_ > 0.001f) {
        sampleGait(out);
    }
    // Over all of it: the drop off a ledge, and what he does with his weight at the bottom.
    if (airBlend_ > 0.001f && fall_) {
        nu::sampleClip(skeleton, *fall_, std::min(fallTime_, fall_->duration), false, scratch_);
        nu::blendPoses(out, scratch_, smooth01(airBlend_), out);
    }
    if (landTime_ >= 0.0f && land_) {
        nu::sampleClip(skeleton, *land_, landTime_, false, scratch_);
        const float in = smooth01(landTime_ / 0.05f);
        const float running = moveBlend_ * smooth01((landTime_ - 0.16f) / 0.20f); // his legs are off again before his back is up
        nu::blendPoses(out, scratch_, landWeight_ * in * smooth01((land_->duration - landTime_) / 0.2f) * (1.0f - running), out);
    }
}

void PlayerAnimator::sampleGait(nu::Pose& out) {
    const nu::Skeleton& skeleton = model_->skeleton();
    // Both runs share one phase, so crossing from one to the other never tangles his feet.
    nu::sampleClip(skeleton, *runFwd_, runPhase_ * runFwd_->duration, true, scratch_);
    if (backBlend_ > 0.001f && runBack_) {
        nu::sampleClip(skeleton, *runBack_, runPhase_ * runBack_->duration, true, scratch2_);
        nu::blendPoses(scratch_, scratch2_, backBlend_, scratch_);
    }
    if (walkBlend_ > 0.001f && walk_) {
        nu::sampleClip(skeleton, *walk_, walkPhase_ * walk_->duration, true, scratch2_);
        nu::blendPoses(scratch_, scratch2_, smooth01(walkBlend_), scratch_);
    }
    if (wadeBlend_ > 0.001f && wade_) {
        nu::sampleClip(skeleton, *wade_, wadePhase_ * wade_->duration, true, scratch2_);
        nu::blendPoses(scratch_, scratch2_, smooth01(wadeBlend_), scratch_);
    }
    nu::blendPoses(out, scratch_, moveBlend_, out);
}

nu::Quat PlayerAnimator::modelRotation(int joint) const {
    const nu::Skeleton& skeleton = model_->skeleton();
    nu::Quat q{1.0f, 0.0f, 0.0f, 0.0f};
    for (int j = joint; j >= 0; j = skeleton.joints[static_cast<size_t>(j)].parent) {
        q = pose_[static_cast<size_t>(j)].rotation * q;
    }
    return q;
}

void PlayerAnimator::bendJoint(int joint, const nu::Vec3& axis, float angle) {
    if (joint < 0 || std::abs(angle) < 1.0e-4f) {
        return;
    }
    const int parent = model_->skeleton().joints[static_cast<size_t>(joint)].parent;
    const nu::Quat parentRot = parent >= 0 ? modelRotation(parent) : nu::Quat{1.0f, 0.0f, 0.0f, 0.0f};
    nu::JointPose& jp = pose_[static_cast<size_t>(joint)];
    jp.rotation = glm::normalize(glm::inverse(parentRot) * glm::angleAxis(angle, axis) * parentRot * jp.rotation);
}

void PlayerAnimator::bendSpine(const nu::Vec3& axis, float angle) {
    for (const auto& [joint, share] : spineTwist_) {
        bendJoint(joint, axis, angle * share);
    }
}

void PlayerAnimator::updateFacing(float dt, const PlayerAnimInput& input, float speed, float moveYaw) {
    aimTime_ = std::max(0.0f, aimTime_ - dt);
    if (input.dashing && glm::dot(input.dashDir, input.dashDir) > 1.0e-6f) {
        dashYaw_ = std::atan2(input.dashDir.x, input.dashDir.z);
    }
    const float aimYaw = std::atan2(input.aimForward.x, input.aimForward.z);
    const bool moving = speed > 1.0f;
    const bool aiming = aimTime_ > 0.0f;
    const auto swing = [&](float target, float rate, float limit) {
        const float step = wrapAngle(target - yaw_) * (1.0f - std::exp(-rate * dt));
        yaw_ = wrapAngle(yaw_ + std::clamp(step, -limit * dt, limit * dt));
    };

    bool backing = false;
    if (dead_ || (full_.action == PlayerAction::Wake && full_.active)) {
        turnTime_ = -1.0f;
    } else if (input.dashing) {
        turnTime_ = -1.0f;
        swing(dashYaw_, 30.0f, 40.0f);
    } else if (moving) {
        turnTime_ = -1.0f;
        const float off = wrapAngle(moveYaw - aimYaw);
        backing = aiming && std::abs(off) > kBackAngle - (backBlend_ > 0.5f ? 0.2f : 0.0f);
        float target = moveYaw;
        if (backing) {
            target = aimYaw + std::clamp(wrapAngle(off - kPi), -kMaxBackLegYaw, kMaxBackLegYaw);
        } else if (aiming) {
            target = aimYaw + std::clamp(off, -kMaxAimLegYaw, kMaxAimLegYaw);
        }
        swing(target, aiming ? kAimTurnRate : kRunTurnRate, kMaxTurnSpeed);
    } else if (aiming) {
        turnTime_ = -1.0f;
        swing(aimYaw, kAimTurnRate, kMaxTurnSpeed);
    } else {
        const float off = wrapAngle(aimYaw - yaw_);
        if (turnTime_ < 0.0f && std::abs(off) > kTurnStart && moveBlend_ < 0.3f) {
            turnTime_ = 0.0f;
            turnFrom_ = yaw_;
            turnAngle_ = std::clamp(off, -1.6f, 1.6f);
        }
        if (turnTime_ >= 0.0f) {
            // Same curve as the clip's planted feet counter (clips.py: turn).
            turnTime_ += dt / kTurnTime;
            yaw_ = wrapAngle(turnFrom_ + turnAngle_ * smooth01(turnTime_));
            if (turnTime_ >= 1.0f) {
                turnTime_ = -1.0f;
            }
        }
    }
    backBlend_ = approach(backBlend_, backing ? 1.0f : 0.0f, 10.0f, dt);

    // What the body leaves over, the spine turns (attacking) or only the head looks at.
    const float off = wrapAngle(aimYaw - yaw_);
    const bool still = dead_ || input.dashing || full_.weight > 0.5f;
    const float twist = still ? 0.0f : aiming ? std::clamp(off, -kMaxTwist, kMaxTwist) : std::clamp(off * 0.25f, -0.28f, 0.28f);
    const float look = still || std::abs(off) > 2.2f ? 0.0f : std::clamp(off - twist, -kMaxLook, kMaxLook);
    twist_ = approach(twist_, twist, aiming ? 16.0f : 6.0f, dt);
    look_ = approach(look_, look, 6.0f, dt);
}

void PlayerAnimator::carryOver(float dt) {
    constexpr float kCarry = 0.20f;
    if (cut_ && shown_.size() == pose_.size()) {
        carry_.resize(pose_.size());
        for (size_t j = 0; j < pose_.size(); ++j) {
            nu::Quat q = glm::normalize(shown_[j].rotation * glm::inverse(pose_[j].rotation));
            carry_[j] = q.w < 0.0f ? -q : q;
        }
        carryTime_ = 0.0f;
    }
    cut_ = false;
    if (carryTime_ >= 0.0f && carry_.size() == pose_.size()) {
        carryTime_ += dt;
        const float left = 1.0f - smooth01(std::min(carryTime_ / kCarry, 1.0f));
        for (size_t j = 0; j < pose_.size(); ++j) {
            pose_[j].rotation = glm::normalize(glm::slerp(nu::Quat{1.0f, 0.0f, 0.0f, 0.0f}, carry_[j], left) * pose_[j].rotation);
        }
        if (left <= 0.0f) {
            carryTime_ = -1.0f;
        }
    }
    shown_ = pose_;
}

std::array<ClothCapsule, 5> PlayerAnimator::legs() const {
    // Measured on the bind pose (left side, metres from the joint): the flesh does not sit on the bone's line.
    constexpr nu::Vec3 kThigh{-0.043f, 0.0f, -0.01f}; // a quarter of the way down
    constexpr nu::Vec3 kKnee{0.0f, 0.0f, 0.04f};
    constexpr nu::Vec3 kShin{0.0f, 0.0f, -0.02f};
    constexpr nu::Vec3 kAnkle{-0.02f, 0.0f, -0.065f};
    const auto place = [&](int joint, const nu::Vec3& offset) {
        return nu::Vec3{modelTransform_ * globals_[static_cast<size_t>(joint)] * nu::Vec4{offset, 1.0f}};
    };
    std::array<ClothCapsule, 5> out{};
    for (size_t side = 0; side < legs_.size(); ++side) {
        const auto [hip, knee, ankle] = legs_[side];
        if (hip < 0 || knee < 0 || ankle < 0) {
            continue;
        }
        const nu::Vec3 mirror{side == 0 ? 1.0f : -1.0f, 1.0f, 1.0f};
        // The knee's own offset turns with the thigh here and with the shin below.
        const nu::Vec3 kneeInThigh = model_->skeleton().joints[static_cast<size_t>(knee)].rest.translation;
        const nu::Vec3 ankleInShin = model_->skeleton().joints[static_cast<size_t>(ankle)].rest.translation;
        out[side * 2] = {place(hip, kneeInThigh * 0.25f + kThigh * mirror), place(hip, kneeInThigh + kKnee * mirror), 0.2f, 0.175f, mirror.x};
        out[side * 2 + 1] = {place(knee, kShin * mirror), place(knee, ankleInShin + kAnkle * mirror), 0.185f, 0.135f, mirror.x};
    }
    if (pelvis_ >= 0) {
        out[4] = {place(pelvis_, {-0.08f, 0.0f, -0.02f}), place(pelvis_, {0.08f, 0.0f, -0.02f}), 0.225f, 0.225f};
    }
    return out;
}

void PlayerAnimator::swingPlates(float dt) {
    constexpr float kStiffness = 240.0f; // toward the animated direction, 1/s^2: they barely give
    constexpr float kDamping = 16.0f;    // 1/s
    constexpr float kOffThigh = 0.09f;   // m: his skirt lies in between
    const nu::Skeleton& skeleton = model_->skeleton();
    const nu::Mat4 toModel = glm::inverse(modelTransform_);
    const auto body = legs();
    const nu::Vec3 left = nu::Vec3{modelTransform_[0]};
    for (HangingPlate& c : plates_) {
        const auto j = static_cast<size_t>(c.joint);
        const auto parent = static_cast<size_t>(skeleton.joints[j].parent);
        const nu::Mat4 local = glm::translate(nu::Mat4{1.0f}, pose_[j].translation) * glm::mat4_cast(pose_[j].rotation);
        const nu::Mat4 hung = globals_[parent] * local;
        const nu::Vec3 hinge{modelTransform_ * hung[3]};
        const nu::Vec3 rest = nu::Vec3{modelTransform_ * (hung * nu::Vec4{c.bone, 1.0f})};
        const float length = glm::length(c.bone);
        if (!platesSettled_ || glm::length(c.tip - rest) > 1.5f) {
            c.tip = rest;
            c.velocity = nu::Vec3{0.0f};
        }
        const nu::Vec3 before = c.tip;
        c.velocity += ((rest - c.tip) * kStiffness + nu::Vec3{0.0f, -9.0f, 0.0f}) * dt;
        c.velocity *= std::exp(-kDamping * dt);
        c.tip += c.velocity * dt;
        // Never into his thigh: outward only, as the cloth under it.
        const float side = c.bone.x > 0.0f ? 1.0f : -1.0f;
        const ClothCapsule& thigh = body[side > 0.0f ? 0 : 2];
        const nu::Vec3 ab = thigh.b - thigh.a;
        const float t = std::clamp(glm::dot(c.tip - thigh.a, ab) / std::max(glm::dot(ab, ab), 1.0e-4f), 0.0f, 1.0f);
        const nu::Vec3 out = c.tip - (thigh.a + ab * t);
        const float radius = glm::mix(thigh.radiusA, thigh.radiusB, t) + kOffThigh;
        if (const float d2 = glm::dot(out, out); d2 < radius * radius) {
            const float along = glm::dot(out, left) * side;
            c.tip += left * (side * (std::sqrt(radius * radius - d2 + along * along) - along));
        }
        const nu::Vec3 dir = c.tip - hinge;
        c.tip = hinge + dir * (length / std::max(glm::length(dir), 1.0e-4f));
        if (dt > 0.0f) {
            c.velocity = (c.tip - before) / dt;
        }
        // Turn the joint so its bone points at the tip.
        const nu::Vec3 want = glm::normalize(nu::Vec3{toModel * nu::Vec4{c.tip - hinge, 0.0f}});
        const nu::Quat hungRot = rotationOf(hung);
        const nu::Vec3 have = glm::normalize(hungRot * c.bone);
        const nu::Quat turned = glm::normalize(between(have, want) * hungRot);
        pose_[j].rotation = glm::normalize(glm::inverse(rotationOf(globals_[parent])) * turned);
        globals_[j] = globals_[parent] * glm::translate(nu::Mat4{1.0f}, pose_[j].translation) *
                      glm::mat4_cast(pose_[j].rotation);
    }
    platesSettled_ = true;
}

void PlayerAnimator::swingCloth(float dt) {
    if (cloth_.empty() || pelvis_ < 0) {
        return;
    }
    const auto hips = static_cast<size_t>(pelvis_);
    const auto body = legs();
    cloth_.step(dt, modelTransform_ * globals_[hips] * model_->skeleton().joints[hips].inverseBind, body, modelTransform_[3].y);
    cloth_.writeJoints(glm::inverse(modelTransform_), globals_);
}

bool PlayerAnimator::consumeFootfall() {
    const bool f = footfall_;
    footfall_ = false;
    return f;
}

void PlayerAnimator::update(float dt, const PlayerAnimInput& input) {
    if (!ready()) {
        return;
    }
    castFlash_ = std::max(0.0f, castFlash_ - dt * 6.0f);

    // Velocity from the position delta (a respawn jump is ignored).
    nu::Vec3 delta = input.position - lastPosition_;
    stepEase_.step(dt, delta.y, glm::length(nu::Vec2{delta.x, delta.z}), input.onGround);
    delta.y = 0.0f;
    lastPosition_ = input.position;
    nu::Vec3 velocity{0.0f};
    if (dt > 0.0f && glm::dot(delta, delta) < 1.0f) {
        velocity = delta / dt;
    }
    const float speed = glm::length(velocity);
    if (dt > 0.0f) {
        accel_ = glm::mix(accel_, (velocity - lastVelocity_) / dt, 1.0f - std::exp(-kAccelSmoothing * dt));
        lastVelocity_ = velocity;
    }
    updateFacing(dt, input, speed, speed > 0.3f ? std::atan2(velocity.x, velocity.z) : yaw_);

    const float moveTarget = dead_ ? 0.0f : std::clamp(speed / 1.2f, 0.0f, 1.0f);
    moveBlend_ = approach(moveBlend_, moveTarget, dead_ || (upper_.active && (upper_.action == PlayerAction::LavaWave || upper_.action == PlayerAction::Ult)) ? 20.0f : 10.0f, dt);

    // Out of a real run he cannot just stand there: the mass has to be braked.
    if (speed > 4.0f && !input.dashing && !input.airborne) {
        runTime_ = std::min(runTime_ + dt, 1.0f);
        stopTime_ = -1.0f;
    } else if (speed < 1.0f) {
        if (runTime_ > 0.3f && stop_ && !dead_ && !input.airborne && landTime_ < 0.0f) {
            stopTime_ = 0.0f;
            cut_ = true;
        }
        runTime_ = 0.0f;
    }
    if (stopTime_ >= 0.0f) {
        stopTime_ += dt;
        if (stopTime_ >= stop_->duration) {
            stopTime_ = -1.0f;
        }
    }

    // Coming off a run he slows into the walk; standing, he starts with it.
    const float walkTarget = input.walking && walk_ ? 1.0f - std::clamp((speed - kWalkClipSpeed - 0.3f) / 2.5f, 0.0f, 1.0f) : 0.0f;
    walkBlend_ = moveBlend_ < 0.05f ? walkTarget : approach(walkBlend_, walkTarget, 6.0f, dt);
    const float lastWalk = walkPhase_;
    if (walk_) {
        walkPhase_ = std::fmod(walkPhase_ + dt * std::max(speed / kWalkClipSpeed, 0.35f) / walk_->duration, 1.0f);
    }
    const bool walking = walkBlend_ > 0.5f;

    // In the air his legs do not run; the fall takes over as soon as there is nothing under him.
    if (input.airborne && !airborne_) {
        fallTime_ = 0.0f;
        landTime_ = -1.0f;
    }
    airborne_ = input.airborne;
    fallTime_ += dt;
    airBlend_ = approach(airBlend_, airborne_ && !dead_ ? 1.0f : 0.0f, airborne_ ? 14.0f : 22.0f, dt);
    if (landTime_ >= 0.0f && land_) {
        landTime_ += dt * (1.0f + 0.35f * moveBlend_);
        if (landTime_ >= land_->duration || dead_) {
            landTime_ = -1.0f;
        }
    }

    sink_ = input.sink;
    wadeBlend_ = wade_ ? approach(wadeBlend_, input.wade, 9.0f, dt) : 0.0f;
    const float lastWade = wadePhase_;
    if (wade_) {
        wadePhase_ = std::fmod(wadePhase_ + dt * std::clamp(speed / kWadeClipSpeed, 0.45f, 1.5f) / wade_->duration, 1.0f);
    }
    const bool wading = wadeBlend_ > 0.5f;

    const bool backing = backBlend_ > 0.5f && runBack_;
    const nu::AnimationClip& stride = backing ? *runBack_ : *runFwd_;
    const float groundSpeed = (backing ? kBackClipSpeed : kRunClipSpeed) * kModelScale;
    const float rate = speed > 0.3f ? std::clamp(speed / groundSpeed, 0.55f, 2.0f) : 1.0f;
    const float lastPhase = runPhase_;
    if (!airborne_) {
        runPhase_ = std::fmod(runPhase_ + dt * rate / stride.duration, 1.0f);
    }
    if (moveBlend_ > 0.5f && full_.weight < 0.5f && !airborne_) {
        const std::array<float, 2>& plants = wading ? kWadePlants : walking ? kWalkPlants : backing ? kBackPlants : kRunPlants;
        const float from = wading ? lastWade : walking ? lastWalk : lastPhase;
        const float to = wading ? wadePhase_ : walking ? walkPhase_ : runPhase_;
        const auto passed = [&](float p) {
            return to < from ? p > from || p <= to : from < p && p <= to;
        };
        pulled_ = pulled_ || (wading && (passed(kWadePulls[0]) || passed(kWadePulls[1])));
        for (size_t foot = 0; foot < plants.size(); ++foot) {
            if (passed(plants[foot])) {
                footfall_ = true;
                footfallFoot_ = static_cast<int>(foot);
            }
        }
    }
    idleTime_ += dt;

    updateLayer(upper_, input.holdAction ? 0.0f : dt);
    if (wakeHold_ > 0.0f && full_.active && full_.action == PlayerAction::Wake) {
        wakeHold_ = std::max(0.0f, wakeHold_ - dt); // still lying there: hold the first frame
        updateLayer(full_, 0.0f);
    } else {
        updateLayer(full_, dt);
    }

    // Standing still, the legs join in (a whole-body sweep); running, falling or in ink, only the torso.
    for (size_t j = 0; j < actionMask_.size(); ++j) {
        actionMask_[j] = std::max(upperMask_[j], (1.0f - moveBlend_) * (1.0f - std::max({airBlend_, input.wade, landTime_ >= 0.0f ? landWeight_ : 0.0f})));
    }

    const nu::Skeleton& skeleton = model_->skeleton();
    sampleLocomotion(pose_);
    if (upper_.weight > 0.0f) {
        upper_.player.evaluate(skeleton, scratch_);
        nu::blendPoses(pose_, scratch_, upper_.weight, pose_, actionMask_);
    }
    // The body carries his legs; the spine turns the chest, and the head the rest of the way.
    bendSpine(nu::Vec3{0.0f, 1.0f, 0.0f}, twist_);
    bendJoint(neck_, nu::Vec3{0.0f, 1.0f, 0.0f}, look_ * 0.4f);
    bendJoint(head_, nu::Vec3{0.0f, 1.0f, 0.0f}, look_ * 0.6f);
    // Weight shift: lean the chest toward the acceleration, in the frame the model is drawn in.
    if (!dead_) {
        const nu::Vec3 modelFwd{std::sin(yaw_), 0.0f, std::cos(yaw_)};
        const nu::Vec3 modelLeft{std::cos(yaw_), 0.0f, -std::sin(yaw_)}; // model +X
        const float pitch = std::clamp(glm::dot(accel_, modelFwd) * kLeanPerAccel, -kMaxLean, kMaxLean);
        const float roll = std::clamp(glm::dot(accel_, modelLeft) * kLeanPerAccel, -kMaxLean, kMaxLean);
        bendSpine(nu::Vec3{1.0f, 0.0f, 0.0f}, pitch); // +X: the top tips toward +Z (forward)
        bendSpine(nu::Vec3{0.0f, 0.0f, 1.0f}, -roll); // -Z: the top tips toward +X
    }
    if (full_.weight > 0.0f) {
        full_.player.evaluate(skeleton, scratch_);
        nu::blendPoses(pose_, scratch_, full_.weight, pose_);
    }

    carryOver(dt);

    nu::Vec3 feet = input.position - nu::Vec3{0.0f, kFootOffset + sink_ - stepEase_.lag(), 0.0f};
    nu::Quat lie{1.0f, 0.0f, 0.0f, 0.0f};
    if (dead_ && full_.active) { // on a stair or a slope he follows the ground: his knees down to it, then all of him
        const float t = full_.player.time();
        feet.y += input.groundRise * smooth01((t - 0.2f) / (kDeathKnees - 0.2f));
        const nu::Vec3 up = input.groundUp;
        lie = glm::slerp(lie, glm::normalize(nu::Quat{1.0f + up.y, up.z, 0.0f, -up.x}), smooth01((t - 2.0f) / (kDeathDown - 2.0f)));
        const nu::Vec3 back = -kDeathBack * nu::Vec3{std::sin(yaw_), 0.0f, std::cos(yaw_)};
        feet += back - lie * back;
    } else if (full_.active && full_.action == PlayerAction::Knockdown) {
        const float down = knockLying(full_.player.time());
        const nu::Vec3 up = input.groundUp;
        feet.y += input.groundRise * down;
        lie = glm::slerp(lie, glm::normalize(nu::Quat{1.0f + up.y, up.z, 0.0f, -up.x}), down);
        const nu::Vec3 back = -kKnockBack * nu::Vec3{std::sin(yaw_), 0.0f, std::cos(yaw_)};
        feet += back - lie * back;
    }
    modelTransform_ = glm::translate(nu::Mat4{1.0f}, feet) * glm::mat4_cast(lie) *
                      glm::rotate(nu::Mat4{1.0f}, yaw_, nu::Vec3{0.0f, 1.0f, 0.0f}) *
                      glm::scale(nu::Mat4{1.0f}, nu::Vec3{kModelScale});
    nu::computeSkinPalette(skeleton, pose_, globals_, palette_);
    swingPlates(dt);
    swingCloth(dt);
    for (size_t j = 0; j < globals_.size(); ++j) {
        palette_[j] = globals_[j] * skeleton.joints[j].inverseBind;
    }
}

void PlayerAnimator::holdPose() {
    heldPalette_ = palette_;
    heldTransform_ = modelTransform_;
}

void PlayerAnimator::setRenderAlpha(float alpha) {
    renderTransform_ = modelTransform_;
    renderPalette_ = palette_;
    if (alpha >= 1.0f || heldPalette_.size() != palette_.size() ||
        jumped(nu::Vec3{heldTransform_[3]}, nu::Vec3{modelTransform_[3]})) {
        return;
    }
    renderTransform_ = mixTransform(heldTransform_, modelTransform_, alpha);
    for (size_t i = 0; i < palette_.size(); ++i) {
        renderPalette_[i] = mixTransform(heldPalette_[i], palette_[i], alpha);
    }
}

void PlayerAnimator::appendDraws(std::vector<nu::DrawItem>& draws, const nu::Vec4& rim, const nu::Vec3& emissive,
                                 float emberScale, float boil) const {
    if (!ready() || renderPalette_.empty()) {
        return;
    }
    const size_t first = draws.size();
    model_->appendDraws(draws, renderTransform_, 0, renderPalette_);
    for (size_t i = first; i < draws.size(); ++i) {
        draws[i].material.mapFlags += nu::kMapMolten;
        draws[i].material.rim = rim;
        draws[i].material.emissive.x += emissive.x;
        draws[i].material.emissive.y += emissive.y;
        draws[i].material.emissive.z += emissive.z;
        draws[i].material.emissiveMapScale *= emberScale;
        draws[i].material.metallic = boil;
    }
}

PlayerAnimator::Placed PlayerAnimator::onSkin(const SkinPoint& point, bool drawn) const {
    const std::vector<nu::Mat4>& palette = drawn ? renderPalette_ : palette_;
    if (palette.empty()) {
        return {nu::Vec3{modelTransform_[3]}, {0.0f, 1.0f, 0.0f}};
    }
    const nu::Mat4 m = (drawn ? renderTransform_ : modelTransform_) * point.blend(palette);
    return {nu::Vec3{m * nu::Vec4{point.position, 1.0f}}, glm::normalize(nu::Vec3{m * nu::Vec4{point.normal, 0.0f}})};
}

bool PlayerAnimator::consumePull() {
    const bool p = pulled_;
    pulled_ = false;
    return p;
}

void PlayerAnimator::land(float weight) {
    if (!land_ || dead_ || full_.active) {
        return;
    }
    landTime_ = 0.0f;
    landWeight_ = std::clamp(weight, 0.0f, 1.0f);
    runPhase_ = std::fmod(kRunPlants[0] + 0.02f, 1.0f); // off again from the leading leg; its plant was the landing
    footfall_ = false;
}

float PlayerAnimator::wadeSurge() const {
    // He hangs longest as a leg comes out (kWadePulls) and is quickest falling onto it.
    return 1.0f - 0.34f * wadeBlend_ * std::cos(4.0f * kPi * (wadePhase_ - 0.20f));
}

std::array<std::array<nu::Vec3, 3>, 2> PlayerAnimator::legJoints() const {
    std::array<std::array<nu::Vec3, 3>, 2> out{};
    for (size_t side = 0; side < legs_.size(); ++side) {
        for (size_t k = 0; k < 3; ++k) {
            const auto j = static_cast<size_t>(legs_[side][k]);
            out[side][k] = j < globals_.size() ? nu::Vec3{modelTransform_ * globals_[j][3]} : nu::Vec3{modelTransform_[3]};
        }
    }
    return out;
}

nu::Vec3 PlayerAnimator::footfallPosition() const {
    const int joint = feet_[static_cast<size_t>(std::clamp(footfallFoot_, 0, 1))];
    nu::Vec3 p = nu::Vec3{modelTransform_[3]};
    if (joint >= 0 && static_cast<size_t>(joint) < globals_.size()) {
        const nu::Vec3 foot{modelTransform_ * globals_[static_cast<size_t>(joint)][3]};
        p.x = foot.x;
        p.z = foot.z;
    }
    return p; // on the ground under the planted foot
}

nu::Vec3 PlayerAnimator::gripPoint() const {
    const auto j = static_cast<size_t>(hands_[0]);
    return j < globals_.size() ? nu::Vec3{modelTransform_ * globals_[j] * nu::Vec4{kFinisherGrip, 1.0f}}
                               : nu::Vec3{modelTransform_ * nu::Vec4{0.0f, 1.6f, 1.2f, 1.0f}};
}

void PlayerAnimator::triggerFinisher(std::string_view name) {
    if (!ready() || dead_) {
        return;
    }
    // The charge is part of the clip; nothing of a run or a brake may show under it.
    upper_.active = false;
    runTime_ = 0.0f;
    stopTime_ = turnTime_ = -1.0f;
    startLayer(full_, PlayerAction::Finisher, clip(name.data()), 1.0f, 0.0f, false, 1.0f);
}

void PlayerAnimator::dropFinisher() {
    if (full_.action == PlayerAction::Finisher) {
        full_.active = false;
    }
}

float PlayerAnimator::actionPhase(PlayerAction action) const {
    const auto* c = upper_.player.clip();
    return upper_.active && upper_.action == action && c && c->duration > 0.0f
               ? std::clamp(upper_.player.time() / c->duration, 0.0f, 1.0f)
               : 0.0f;
}

void PlayerAnimator::syncReload(float remaining, float duration) {
    if (dead_ || remaining <= 0.0f || duration <= 0.0f) {
        if (upper_.action == PlayerAction::Reload) {
            upper_.active = false;
        }
        return;
    }
    // Preserve the sweep / cross even when the last shot starts an automatic reload.
    // Rejoin the running timer at its actual phase so the impact never replays.
    const bool reloading = upper_.active && upper_.action == PlayerAction::Reload;
    const float phase = std::clamp(1.0f - remaining / duration, 0.0f, 1.0f);
    const bool running = clip("reload_run") && moveBlend_ > (reloading && reloadRunning_ ? 0.35f : 0.6f);
    if (reloading && (running == reloadRunning_ || phase > kReloadImpact - 0.08f)) {
        return;
    }
    if (upper_.active && ((upper_.action == PlayerAction::Barrier && upper_.player.time() < 0.45f) ||
                          (upper_.action == PlayerAction::LavaWave && upper_.player.time() < 0.75f))) {
        return;
    }
    const auto* onTheRun = running ? clip("reload_run") : nullptr;
    if (const auto* c = onTheRun ? onTheRun : clip("reload")) {
        reloadRunning_ = onTheRun != nullptr;
        startLayer(upper_, PlayerAction::Reload, c, c->duration / duration, phase * c->duration, false, 1.0f);
    }
}

std::array<nu::Mat4, 2> PlayerAnimator::palms() const {
    std::array<nu::Mat4, 2> result;
    for (size_t i = 0; i < hands_.size(); ++i) {
        const auto j = static_cast<size_t>(hands_[i]);
        result[i] = j < globals_.size()
                        ? glm::translate(modelTransform_ * globals_[j], nu::Vec3{0.0f, -0.2f, 0.05f})
                        : glm::translate(modelTransform_, nu::Vec3{i == 0 ? 0.6f : -0.6f, 1.1f, 0.0f});
    }
    return result;
}

std::array<nu::Vec3, PlayerAnimator::kVentCount> PlayerAnimator::vents() const {
    std::array<nu::Vec3, kVentCount> at;
    at.fill(nu::Vec3{modelTransform_[3]});
    for (size_t i = 0; i < ventJoints_.size(); ++i) {
        const auto& [joint, offset] = ventJoints_[i];
        if (joint >= 0 && static_cast<size_t>(joint) < globals_.size()) {
            at[i] = nu::Vec3{modelTransform_ * globals_[static_cast<size_t>(joint)] * nu::Vec4{offset, 1.0f}};
        }
    }
    const auto claws = palms();
    at[kVentCount - 2] = nu::Vec3{claws[0][3]};
    at[kVentCount - 1] = nu::Vec3{claws[1][3]};
    return at;
}

std::array<nu::Vec3, PlayerAnimator::kBodyCount> PlayerAnimator::bodyPoints() const {
    std::array<nu::Vec3, kBodyCount> at;
    at.fill(nu::Vec3{modelTransform_[3]} + nu::Vec3{0.0f, 1.0f, 0.0f});
    for (size_t i = 0; i < at.size(); ++i) {
        if (bodyJoints_[i] >= 0 && static_cast<size_t>(bodyJoints_[i]) < globals_.size()) {
            at[i] = nu::Vec3{modelTransform_ * globals_[static_cast<size_t>(bodyJoints_[i])][3]};
        }
    }
    return at;
}

nu::Vec3 PlayerAnimator::castHandPosition() const {
    return nu::Vec3{palms()[castHand_][3]};
}

} // namespace nine
