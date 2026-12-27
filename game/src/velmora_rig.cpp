#include "velmora_rig.hpp"

#include "nu/core/log.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace nine {
namespace {

const nu::Vec3 kPoint{0.867f, -5.228f, 0.675f}; // from her wrist to the point of the left scythe (solver.py: TIP)
constexpr float kGazeRate = 2.2f;               // per second
constexpr float kGazeYaw = 0.75f;               // radians, over neck and head
constexpr float kGazePitch = 0.45f;

const nu::AnimationClip* find(std::span<const nu::AnimationClip> clips, std::string_view name) {
    const auto it = std::find_if(clips.begin(), clips.end(), [&](const nu::AnimationClip& c) { return c.name == name; });
    return it == clips.end() ? nullptr : &*it;
}

nu::Quat turnOf(const nu::Mat4& m) {
    nu::Mat3 r{m};
    for (int i = 0; i < 3; ++i) {
        r[i] = glm::normalize(r[i]);
    }
    return glm::normalize(glm::quat_cast(r));
}

/// The joint in model space as `pose` has it.
nu::Mat4 modelSpace(const nu::Skeleton& skeleton, const nu::Pose& pose, int joint) {
    nu::Mat4 m{1.0f};
    for (int j = joint; j >= 0; j = skeleton.joints[static_cast<size_t>(j)].parent) {
        const auto& t = pose[static_cast<size_t>(j)];
        m = glm::translate(nu::Mat4{1.0f}, t.translation) * glm::mat4_cast(t.rotation) * glm::scale(nu::Mat4{1.0f}, t.scale) * m;
    }
    return m;
}

/// Turns a joint by `by`, given in model space, about itself.
void turn(const nu::Skeleton& skeleton, nu::Pose& pose, int joint, const nu::Quat& by) {
    const int parent = skeleton.joints[static_cast<size_t>(joint)].parent;
    const nu::Quat above = parent >= 0 ? turnOf(modelSpace(skeleton, pose, parent)) : nu::Quat{1.0f, 0.0f, 0.0f, 0.0f};
    auto& r = pose[static_cast<size_t>(joint)].rotation;
    r = glm::normalize(glm::inverse(above) * by * above * r);
}

size_t blowIndex(QueenMove move) {
    return static_cast<size_t>(move) - static_cast<size_t>(QueenMove::Slam);
}

} // namespace

nu::Vec3 VelmoraRig::tipOf(const nu::Mat4& blade, bool left) {
    return nu::Vec3{blade * nu::Vec4{left ? kPoint.x : -kPoint.x, kPoint.y, kPoint.z, 1.0f}};
}

void VelmoraRig::load(const nu::Skeleton& skeleton, std::span<const nu::AnimationClip> clips) {
    usable_ = true;
    const auto joint = [&](const std::string& name) {
        const int j = skeleton.find(name);
        if (j < 0) {
            NU_LOG_WARN("Velmora has no joint '{}'", name);
            usable_ = false;
        }
        return j;
    };
    thorax_ = joint("thorax");
    jaw_ = joint("jaw");
    neck_ = {joint("neck1"), joint("neck2"), joint("head")};
    for (size_t e = 0; e < kQueenEyes; ++e) {
        const std::string name{kQueenEyeNames[e]};
        eyes_[e] = joint("eye_" + name);
        eyeMask_[e].assign(skeleton.joints.size(), 0.0f);
        for (const char* part : {"eye_", "lidu_", "lidl_", "gore_"}) {
            if (const int j = skeleton.find(part + name); j >= 0) {
                eyeMask_[e][static_cast<size_t>(j)] = 1.0f;
            }
        }
    }
    burst_ = find(clips, "eyes_burst");
    gone_ = find(clips, "eyes_gone");
    const auto bone = [&](const char* a, const char* b, float radius) { bones_.push_back({joint(a), joint(b), radius}); };
    bones_.clear();
    bone("abdomen", "hip", 2.7f);
    bone("hip", "thorax", 2.3f);
    bone("thorax", "collar", 2.1f);
    bone("neck1", "head", 1.0f);
    bone("head", "jaw", 1.0f);
    for (const std::string s : {"l", "r"}) {
        bone(("arm_" + s + "_upper").c_str(), ("arm_" + s + "_fore").c_str(), 0.75f);
        bone(("arm_" + s + "_fore").c_str(), ("arm_" + s + "_blade").c_str(), 0.6f);
        bone(("leg_f" + s + "_coxa").c_str(), ("leg_f" + s + "_foot").c_str(), 0.6f);
        bone(("leg_r" + s + "_coxa").c_str(), ("leg_r" + s + "_foot").c_str(), 0.6f);
    }
    if (!usable_) {
        return;
    }
    nu::Pose pose;
    for (const bool left : {true, false}) {
        Arm& arm = arms_[left ? 0 : 1];
        const std::string s = left ? "arm_l_" : "arm_r_";
        arm.upper = joint(s + "upper");
        arm.fore = joint(s + "fore");
        arm.blade = joint(s + "blade");
        for (const QueenMove move : {QueenMove::Slam, QueenMove::Sweep, QueenMove::Pierce, QueenMove::Crush}) {
            const QueenClip strike = queenClip(move, QueenPart::Middle, left);
            const nu::AnimationClip* clip = find(clips, strike.name);
            if (clip == nullptr) {
                usable_ = false;
                return;
            }
            const bool sweeps = move == QueenMove::Sweep;
            // A blow ends at the end of its strike, but for the sweep: that one is aimed by its middle.
            nu::sampleClip(skeleton, *clip, sweeps ? 0.23f : strike.seconds, false, pose);
            arm.blows[blowIndex(move)] = {nu::Vec3{modelSpace(skeleton, pose, arm.upper)[3]}, tipOf(modelSpace(skeleton, pose, arm.blade), left)};
            for (size_t k = 0; sweeps && k < kSweepSteps; ++k) {
                nu::sampleClip(skeleton, *clip, strike.hit + (0.36f - strike.hit) * static_cast<float>(k) / (kSweepSteps - 1), false, pose);
                arm.sweep[k] = tipOf(modelSpace(skeleton, pose, arm.blade), left);
            }
        }
    }
}

const VelmoraRig::Reach& VelmoraRig::reach(QueenMove move, bool left) const {
    return arms_[left ? 0 : 1].blows[blowIndex(move)];
}

nu::Vec3 VelmoraRig::lands(QueenMove move, bool left, const nu::Vec3& want) const {
    const Reach& r = reach(move, left);
    return queenLands(queenAim(r.shoulder, r.tip, want, left), r.shoulder, r.tip);
}

nu::Vec3 VelmoraRig::sweepAt(bool left, const nu::Vec3& mark, float share) const {
    const Reach& r = reach(QueenMove::Sweep, left);
    const QueenAim aim = queenAim(r.shoulder, r.tip, mark, left);
    const float at = std::clamp(share, 0.0f, 1.0f) * static_cast<float>(kSweepSteps - 1);
    const auto k = std::min(static_cast<size_t>(at), kSweepSteps - 2);
    const auto& path = arms_[left ? 0 : 1].sweep;
    return queenLands(aim, r.shoulder, glm::mix(path[k], path[k + 1], at - static_cast<float>(k)));
}

void VelmoraRig::bend(const Enemy& e, const nu::Skeleton& skeleton, const nu::Mat4& root, nu::Vec2& gaze, float dt, nu::Pose& pose, nu::Pose& layer) const {
    if (!usable_) {
        return;
    }
    const QueenState& q = e.queen;
    const nu::Mat4 home = glm::inverse(root);
    const QueenClip clip = queenClip(q.move, q.part, q.left);
    if (isAimed(q.move)) {
        const float weight = aimWeight(q.part, q.time / clip.seconds);
        for (const bool left : {true, false}) {
            if (q.move != QueenMove::Crush && left != q.left) {
                continue;
            }
            const Reach& r = reach(q.move, left);
            const nu::Vec3 want{home * nu::Vec4{q.mark[left ? 0 : 1], 1.0f}};
            const QueenAim aim = queenAim(r.shoulder, r.tip, want, left);
            const int upper = arms_[left ? 0 : 1].upper;
            turn(skeleton, pose, upper, glm::slerp(nu::Quat{1.0f, 0.0f, 0.0f, 0.0f}, aim.turn, weight));
            pose[static_cast<size_t>(upper)].scale *= glm::mix(1.0f, aim.stretch, weight);
        }
    }
    // Her head follows him, unless she is busy with something else, or blind.
    nu::Vec2 want{0.0f};
    if (e.alive && !q.blind() && (q.move == QueenMove::Idle || (isAimed(q.move) && q.part != QueenPart::Middle))) {
        const nu::Vec3 to = nu::Vec3{home * nu::Vec4{q.look, 1.0f}} - nu::Vec3{modelSpace(skeleton, pose, neck_[0])[3]};
        want = {std::clamp(std::atan2(to.x, to.z), -kGazeYaw, kGazeYaw), std::clamp(std::atan2(-to.y, std::max(1.0f, glm::length(nu::Vec2{to.x, to.z}))) - 0.35f, -kGazePitch, kGazePitch)};
    }
    gaze += (want - gaze) * std::min(1.0f, kGazeRate * dt);
    for (const int j : neck_) {
        turn(skeleton, pose, j, glm::angleAxis(gaze.x / 3.0f, nu::Vec3{0.0f, 1.0f, 0.0f}) * glm::angleAxis(gaze.y / 3.0f, nu::Vec3{1.0f, 0.0f, 0.0f}));
    }
    for (size_t k = 0; k < kQueenEyes; ++k) {
        const nu::AnimationClip* over = q.eyeOut[k] < 0.0f ? nullptr : q.eyeOut[k] < kEyeBurst ? burst_ : gone_;
        if (over != nullptr) {
            nu::sampleClip(skeleton, *over, over == burst_ ? q.eyeOut[k] : 0.0f, false, layer);
            nu::blendPoses(pose, layer, 1.0f, pose, eyeMask_[k]);
        }
    }
}

QueenBody VelmoraRig::body(const nu::Mat4& root, std::span<const nu::Mat4> globals) const {
    QueenBody b;
    if (!usable_ || globals.empty()) {
        return b;
    }
    const auto at = [&](int j) { return nu::Vec3{root * globals[static_cast<size_t>(j)][3]}; };
    for (size_t k = 0; k < kQueenEyes; ++k) {
        b.eyes[k] = at(eyes_[k]);
    }
    for (const Bone& bone : bones_) {
        b.parts.push_back({at(bone.a), at(bone.b), bone.radius});
    }
    for (const size_t s : {size_t{0}, size_t{1}}) {
        const nu::Mat4 blade = root * globals[static_cast<size_t>(arms_[s].blade)];
        b.scythes[s] = {nu::Vec3{blade[3]}, tipOf(blade, s == 0)};
        b.parts.push_back({b.scythes[s][0], b.scythes[s][1], 0.4f});
    }
    b.chest = at(thorax_);
    b.mouth = at(jaw_);
    return b;
}

} // namespace nine
