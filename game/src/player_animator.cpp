#include "player_animator.hpp"

#include "player_body.hpp"

#include "nu/core/log.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

namespace nine {
namespace {

constexpr float kPi = 3.14159265f;
constexpr float kModelScale = 1.0f;    // chr_scoriath is authored at 2.3 m
constexpr float kFootOffset = kPlayerFootOffset;
// Measured by rig_and_export.py (assets/source/character/chr_scoriath/clips.json).
constexpr float kRunClipSpeed = 6.52f;              // run_fwd ground speed at 1x, m/s (v0.13.1 body)
constexpr std::array<float, 2> kRunPlants{0.107f, 0.571f}; // left, right foot plants, phase of run_fwd
constexpr float kTurnRate = 6.0f;      // facing catch-up (1/s, exponential): a heavy body (v0.13: was 10)
// Weight shift (v0.13, PLAYTEST #10): the chest leans toward his ground acceleration: forward
// as he sets off, back as he stops, into a turn.
constexpr float kLeanPerAccel = 0.0065f; // radians per m/s^2
constexpr float kMaxLean = 0.2f;         // ~11 deg
constexpr float kAccelSmoothing = 7.0f;  // 1/s: the acceleration is noisy at 60 Hz
constexpr float kLegTurnRate = 8.0f;   // legs swinging toward the move direction
constexpr float kMaxLegYaw = 1.22f;    // 70 deg: legs never turn further from the aim than this
constexpr float kMaxBackLegYaw = 0.7f; // 40 deg while backpedalling
constexpr float kLayerFadeIn = 0.08f;
constexpr float kLayerFadeOut = 0.15f;
constexpr float kWakeSpeed = 0.6f;     // centuries in the river: he gets up slowly

/// Joints that act out upper-body moves (others keep running). Names are prefixes, so the
/// finger chains follow their hands. UAL rig (Quaternius Universal Animation Library).
struct MaskEntry {
    std::string_view prefix;
    float weight;
};
constexpr MaskEntry kUpperBody[] = {
    {"spine_01", 0.3f}, {"spine_02", 0.6f}, {"spine_03", 1.0f}, {"neck_01", 1.0f}, {"Head", 1.0f},
    {"clavicle_", 1.0f}, {"upperarm_", 1.0f}, {"lowerarm_", 1.0f}, {"hand_", 1.0f},
    {"thumb_", 1.0f}, {"index_", 1.0f}, {"middle_", 1.0f}, {"ring_", 1.0f}, {"pinky_", 1.0f},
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

float approach(float current, float target, float rate, float dt) {
    return current + (target - current) * (1.0f - std::exp(-rate * dt));
}

} // namespace

bool PlayerAnimator::load(nu::Renderer& renderer, const std::filesystem::path& path) {
    if (!std::filesystem::exists(path)) {
        NU_LOG_WARN("Player model not found: {} (drawing the capsule)", path.string());
        return false;
    }
    model_ = nu::ModelAsset::load(renderer, path);
    if (!model_ || !model_->skinned()) {
        NU_LOG_WARN("Player model {} is missing or has no skin (drawing the capsule)", path.string());
        destroy(renderer);
        return false;
    }
    idle_ = clip("idle");
    runFwd_ = clip("run_fwd");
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
    hands_ = {skeleton.find("hand_l"), skeleton.find("hand_r")}; // Spell_Simple_Shoot thrusts the left palm
    feet_ = {skeleton.find("foot_l"), skeleton.find("foot_r")};
    return true;
}

void PlayerAnimator::destroy(nu::Renderer& renderer) {
    if (model_) {
        model_->destroy(renderer);
        model_.reset();
    }
    idle_ = runFwd_ = nullptr;
    palette_.clear();
    globals_.clear();
}

const nu::AnimationClip* PlayerAnimator::clip(const char* name) const {
    return model_ ? model_->findAnimation(name) : nullptr;
}

void PlayerAnimator::reset(const PlayerAnimInput& input) {
    upper_ = ActionLayer{};
    full_ = ActionLayer{};
    idleTime_ = 0.0f;
    runPhase_ = 0.0f;
    moveBlend_ = 0.0f;
    moveDir_ = {0.0f, 1.0f};
    castFlash_ = 0.0f;
    dead_ = false;
    legYaw_ = 0.0f;
    backBlend_ = 0.0f;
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
    // Already acting: crossfade inside the layer; otherwise the layer itself fades in over the base.
    layer.player.play(clip, layer.active ? 0.08f : 0.0f, false, speed, startTime);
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
    switch (action) {
    case PlayerAction::Cast: {
        // Shots still fire and flash while a two-handed gesture owns the torso.
        if (upper_.active && (upper_.action == PlayerAction::LavaWave || upper_.action == PlayerAction::Barrier)) {
            castFlash_ = 1.0f;
            return;
        }
        // Rapid fire restarts from just before the release instead of the full wind-up.
        const bool chaining = upper_.active && upper_.action == PlayerAction::Cast;
        startLayer(upper_, action, clip("cast"), 1.5f, chaining ? 0.22f : 0.1f, false, 1.0f);
        castFlash_ = 1.0f;
        break;
    }
    case PlayerAction::LavaWave:
        startLayer(upper_, action, clip("lava_wave"), 1.0f, 0.0f, false, 1.0f);
        break;
    case PlayerAction::Barrier:
        startLayer(upper_, action, clip("barrier"), 1.0f, 0.0f, false, 1.0f);
        break;
    case PlayerAction::Ult:
        startLayer(upper_, action, clip("ult"), 1.1f, 0.0f, false, 1.0f);
        break;
    case PlayerAction::Reload:
        syncReload(duration, duration);
        break;
    case PlayerAction::Hit:
        // Flinches never cut an attack short.
        if (!upper_.active || upper_.action == PlayerAction::Hit) {
            startLayer(upper_, action, clip("hit"), 1.2f, 0.0f, false, 0.7f);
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
    case PlayerAction::Death:
        dead_ = true;
        upper_.active = false;
        startLayer(full_, action, clip("death"), 1.0f, 0.0f, true, 1.0f);
        break;
    case PlayerAction::Wake: // the intro: lying on the shore -> up on one knee -> standing
        upper_.active = false;
        startLayer(full_, action, clip("wake"), kWakeSpeed, 0.0f, false, 1.0f);
        full_.weight = full_.active ? 1.0f : 0.0f; // already lying there on the first frame
        full_.age = kLayerFadeIn;
        wakeHold_ = std::max(0.0f, duration);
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
    float w = layer.strength * std::min(1.0f, layer.age / kLayerFadeIn);
    if (!layer.hold) {
        w = std::min(w, layer.strength * std::min(1.0f, remaining / kLayerFadeOut));
        if (layer.player.finished()) {
            layer.active = false;
        }
    }
    layer.weight = w;
}

void PlayerAnimator::sampleLocomotion(nu::Pose& out) {
    const nu::Skeleton& skeleton = model_->skeleton();
    nu::sampleClip(skeleton, *idle_, idleTime_, true, out);
    if (moveBlend_ <= 0.001f) {
        return;
    }
    // One forward run; the legs are turned toward the move direction by legYaw_ (see update)
    // and the same run played in reverse is the backpedal.
    nu::sampleClip(skeleton, *runFwd_, runPhase_ * runFwd_->duration, true, scratch_);
    if (backBlend_ > 0.001f) {
        nu::sampleClip(skeleton, *runFwd_, (1.0f - runPhase_) * runFwd_->duration, true, scratch2_);
        nu::blendPoses(scratch_, scratch2_, backBlend_, scratch_);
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

void PlayerAnimator::bendSpine(const nu::Vec3& axis, float angle) {
    if (std::abs(angle) < 1.0e-4f) {
        return;
    }
    const nu::Skeleton& skeleton = model_->skeleton();
    for (const auto& [joint, share] : spineTwist_) {
        const int parent = skeleton.joints[static_cast<size_t>(joint)].parent;
        const nu::Quat parentRot = parent >= 0 ? modelRotation(parent) : nu::Quat{1.0f, 0.0f, 0.0f, 0.0f};
        const nu::Quat twist = glm::angleAxis(angle * share, axis);
        nu::JointPose& jp = pose_[static_cast<size_t>(joint)];
        jp.rotation = glm::normalize(glm::inverse(parentRot) * twist * parentRot * jp.rotation);
    }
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

    // Facing follows the aim (the camera), smoothly; during the dash, the (steered) dash.
    const bool dashing = input.dashing;
    if (dashing && glm::dot(input.dashDir, input.dashDir) > 1.0e-6f) {
        dashYaw_ = std::atan2(input.dashDir.x, input.dashDir.z);
    }
    if (!dead_ && glm::dot(input.aimForward, input.aimForward) > 1.0e-6f) {
        const float target = dashing ? dashYaw_ : std::atan2(input.aimForward.x, input.aimForward.z);
        const float rate = dashing ? 30.0f : kTurnRate;
        yaw_ = wrapAngle(yaw_ + wrapAngle(target - yaw_) * (1.0f - std::exp(-rate * dt)));
    }

    // Velocity from the position delta (a respawn jump is ignored).
    nu::Vec3 delta = input.position - lastPosition_;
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
    const nu::Vec3 fwd{std::sin(yaw_), 0.0f, std::cos(yaw_)};
    const nu::Vec3 right{-fwd.z, 0.0f, fwd.x};

    const float moveTarget = dead_ ? 0.0f : std::clamp(speed / 1.2f, 0.0f, 1.0f);
    moveBlend_ = approach(moveBlend_, moveTarget, dead_ ? 20.0f : 10.0f, dt);
    if (speed > 0.3f) {
        const nu::Vec2 local = nu::Vec2{glm::dot(velocity, right), glm::dot(velocity, fwd)} / speed;
        moveDir_ = glm::normalize(glm::mix(moveDir_, local, 1.0f - std::exp(-12.0f * dt)) + nu::Vec2{0.0f, 1.0e-4f});
    }
    // Legs: run toward the move direction (up to 70 deg off the aim), or backpedal facing it.
    const float moveAngle = std::atan2(moveDir_.x, moveDir_.y); // 0 forward, +pi/2 right
    const bool backward = std::abs(moveAngle) > kPi * 0.56f;
    backBlend_ = approach(backBlend_, backward ? 1.0f : 0.0f, 8.0f, dt);
    float legTarget = backward ? std::clamp(wrapAngle(moveAngle - kPi), -kMaxBackLegYaw, kMaxBackLegYaw)
                               : std::clamp(moveAngle, -kMaxLegYaw, kMaxLegYaw);
    if (moveBlend_ < 0.05f || dead_ || full_.weight > 0.5f) {
        legTarget = 0.0f;
    }
    legYaw_ = approach(legYaw_, legTarget, kLegTurnRate, dt);

    const float groundSpeed = kRunClipSpeed * kModelScale;
    const float rate = speed > 0.3f ? std::clamp(speed / groundSpeed, 0.55f, 2.0f) : 1.0f;
    const float lastPhase = runPhase_;
    runPhase_ = std::fmod(runPhase_ + dt * rate / runFwd_->duration, 1.0f);
    if (moveBlend_ > 0.5f && full_.weight < 0.5f) {
        for (size_t foot = 0; foot < kRunPlants.size(); ++foot) {
            const float p = backBlend_ > 0.5f ? 1.0f - kRunPlants[foot] : kRunPlants[foot];
            const bool wrapped = runPhase_ < lastPhase;
            if ((!wrapped && lastPhase < p && p <= runPhase_) || (wrapped && (p > lastPhase || p <= runPhase_))) {
                footfall_ = true;
                footfallFoot_ = static_cast<int>(foot);
            }
        }
    }
    idleTime_ += dt;

    updateLayer(upper_, dt);
    if (wakeHold_ > 0.0f && full_.active && full_.action == PlayerAction::Wake) {
        wakeHold_ = std::max(0.0f, wakeHold_ - dt); // still lying there: hold the first frame
        updateLayer(full_, 0.0f);
    } else {
        updateLayer(full_, dt);
    }

    // Standing still, the legs join in (a whole-body sweep); running, only the torso.
    for (size_t j = 0; j < actionMask_.size(); ++j) {
        actionMask_[j] = std::max(upperMask_[j], 1.0f - moveBlend_);
    }

    const nu::Skeleton& skeleton = model_->skeleton();
    sampleLocomotion(pose_);
    if (upper_.weight > 0.0f) {
        upper_.player.evaluate(skeleton, scratch_);
        nu::blendPoses(pose_, scratch_, upper_.weight, pose_, actionMask_);
    }
    // The legs carry the whole model round by legYaw_; the spine turns the chest back to the aim.
    // (Model yaw is measured the other way round from the move angle: +yaw turns toward -x.)
    bendSpine(nu::Vec3{0.0f, 1.0f, 0.0f}, legYaw_);
    // Weight shift: lean the chest toward the acceleration, in the frame the model is drawn in.
    if (!dead_) {
        const float modelYaw = yaw_ - legYaw_;
        const nu::Vec3 modelFwd{std::sin(modelYaw), 0.0f, std::cos(modelYaw)};
        const nu::Vec3 modelLeft{std::cos(modelYaw), 0.0f, -std::sin(modelYaw)}; // model +X
        const float pitch = std::clamp(glm::dot(accel_, modelFwd) * kLeanPerAccel, -kMaxLean, kMaxLean);
        const float roll = std::clamp(glm::dot(accel_, modelLeft) * kLeanPerAccel, -kMaxLean, kMaxLean);
        bendSpine(nu::Vec3{1.0f, 0.0f, 0.0f}, pitch); // +X: the top tips toward +Z (forward)
        bendSpine(nu::Vec3{0.0f, 0.0f, 1.0f}, -roll); // -Z: the top tips toward +X
    }
    if (full_.weight > 0.0f) {
        full_.player.evaluate(skeleton, scratch_);
        nu::blendPoses(pose_, scratch_, full_.weight, pose_);
    }
    nu::computeSkinPalette(skeleton, pose_, globals_, palette_);

    const nu::Vec3 feet = input.position - nu::Vec3{0.0f, kFootOffset, 0.0f};
    modelTransform_ = glm::translate(nu::Mat4{1.0f}, feet) *
                      glm::rotate(nu::Mat4{1.0f}, yaw_ - legYaw_, nu::Vec3{0.0f, 1.0f, 0.0f}) *
                      glm::scale(nu::Mat4{1.0f}, nu::Vec3{kModelScale});
}

void PlayerAnimator::appendDraws(std::vector<nu::DrawItem>& draws, const nu::Vec4& rim, const nu::Vec3& emissive,
                                 float emberScale) const {
    if (!ready() || palette_.empty()) {
        return;
    }
    const size_t first = draws.size();
    model_->appendDraws(draws, modelTransform_, 0, palette_);
    for (size_t i = first; i < draws.size(); ++i) {
        draws[i].material.rim = rim;
        draws[i].material.emissive.x += emissive.x;
        draws[i].material.emissive.y += emissive.y;
        draws[i].material.emissive.z += emissive.z;
        draws[i].material.emissiveMapScale *= emberScale;
    }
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
    if (upper_.active && (upper_.action == PlayerAction::Reload ||
                          (upper_.action == PlayerAction::Barrier && upper_.player.time() < 0.32f) ||
                          (upper_.action == PlayerAction::LavaWave && upper_.player.time() < 0.30f))) {
        return;
    }
    if (const auto* c = clip("reload")) {
        const float phase = std::clamp(1.0f - remaining / duration, 0.0f, 1.0f);
        startLayer(upper_, PlayerAction::Reload, c, c->duration / duration, phase * c->duration, false, 1.0f);
    }
}

std::array<nu::Mat4, 2> PlayerAnimator::palms() const {
    std::array<nu::Mat4, 2> result;
    for (size_t i = 0; i < hands_.size(); ++i) {
        const auto j = static_cast<size_t>(hands_[i]);
        result[i] = j < globals_.size()
                        ? glm::translate(modelTransform_ * globals_[j], nu::Vec3{0.0f, 0.12f, 0.0f})
                        : glm::translate(modelTransform_, nu::Vec3{i == 0 ? 0.6f : -0.6f, 1.1f, 0.0f});
    }
    return result;
}

nu::Vec3 PlayerAnimator::castHandPosition() const {
    return nu::Vec3{palms()[0][3]};
}

} // namespace nine
