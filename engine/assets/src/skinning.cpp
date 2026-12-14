#include "nu/assets/skinning.hpp"

#include <algorithm>
#include <cmath>

namespace nu {
namespace {

Quat normalizedOrIdentity(const Quat& q) {
    const float len = glm::length(q);
    return len > 1.0e-6f ? q / len : Quat{1.0f, 0.0f, 0.0f, 0.0f};
}

/// glm::slerp already takes the shortest path; normalise to stop drift over many blends.
Quat slerpShortest(const Quat& a, const Quat& b, float t) {
    return normalizedOrIdentity(glm::slerp(a, b, t));
}

Vec3 readVec3(const std::vector<float>& values, size_t index) {
    const size_t i = index * 3;
    if (i + 2 >= values.size()) {
        return Vec3{0.0f};
    }
    return {values[i], values[i + 1], values[i + 2]};
}

Quat readQuat(const std::vector<float>& values, size_t index) {
    const size_t i = index * 4;
    if (i + 3 >= values.size()) {
        return Quat{1.0f, 0.0f, 0.0f, 0.0f};
    }
    // glTF stores x, y, z, w; glm::quat's constructor takes w first.
    return normalizedOrIdentity(Quat{values[i + 3], values[i], values[i + 1], values[i + 2]});
}

/// Index of the stored value for key `key` (cubic spline keeps in-tangent, value, out-tangent).
size_t valueIndex(const AnimationChannel& ch, size_t key) {
    return ch.interpolation == AnimationChannel::Interpolation::CubicSpline ? key * 3 + 1 : key;
}

void sampleChannel(const AnimationChannel& ch, float t, JointPose& pose) {
    const std::vector<float>& times = ch.times;
    if (times.empty()) {
        return;
    }
    size_t k0 = 0;
    size_t k1 = 0;
    float u = 0.0f;
    if (t <= times.front()) {
        k0 = k1 = 0;
    } else if (t >= times.back()) {
        k0 = k1 = times.size() - 1;
    } else {
        const auto it = std::upper_bound(times.begin(), times.end(), t);
        k1 = static_cast<size_t>(it - times.begin());
        k0 = k1 - 1;
        const float span = times[k1] - times[k0];
        u = span > 1.0e-6f ? (t - times[k0]) / span : 0.0f;
    }
    if (ch.interpolation == AnimationChannel::Interpolation::Step) {
        k1 = k0;
        u = 0.0f;
    }

    const size_t i0 = valueIndex(ch, k0);
    const size_t i1 = valueIndex(ch, k1);
    switch (ch.path) {
    case AnimationChannel::Path::Translation:
        pose.translation = glm::mix(readVec3(ch.values, i0), readVec3(ch.values, i1), u);
        break;
    case AnimationChannel::Path::Scale:
        pose.scale = glm::mix(readVec3(ch.values, i0), readVec3(ch.values, i1), u);
        break;
    case AnimationChannel::Path::Rotation:
        pose.rotation = slerpShortest(readQuat(ch.values, i0), readQuat(ch.values, i1), u);
        break;
    }
}

Mat4 composeTrs(const JointPose& p) {
    return glm::translate(Mat4{1.0f}, p.translation) * glm::mat4_cast(p.rotation) * glm::scale(Mat4{1.0f}, p.scale);
}

} // namespace

void Skeleton::finalize() {
    const int count = static_cast<int>(joints.size());
    std::vector<std::vector<int>> children(joints.size());
    std::vector<int> roots;
    for (int i = 0; i < count; ++i) {
        const int parent = joints[static_cast<size_t>(i)].parent;
        if (parent >= 0 && parent < count && parent != i) {
            children[static_cast<size_t>(parent)].push_back(i);
        } else {
            joints[static_cast<size_t>(i)].parent = -1;
            roots.push_back(i);
        }
    }
    order.clear();
    order.reserve(joints.size());
    // Breadth-first from the roots: every parent lands before its children.
    std::vector<int> queue = roots;
    for (size_t head = 0; head < queue.size() && queue.size() <= joints.size(); ++head) {
        const int j = queue[head];
        order.push_back(j);
        for (int c : children[static_cast<size_t>(j)]) {
            queue.push_back(c);
        }
    }
}

int Skeleton::find(std::string_view name) const {
    for (size_t i = 0; i < joints.size(); ++i) {
        if (joints[i].name == name) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

Pose Skeleton::restPose() const {
    Pose pose(joints.size());
    for (size_t i = 0; i < joints.size(); ++i) {
        pose[i] = joints[i].rest;
    }
    return pose;
}

void sampleClip(const Skeleton& skeleton, const AnimationClip& clip, float time, bool loop, Pose& out) {
    out.resize(skeleton.joints.size());
    for (size_t i = 0; i < skeleton.joints.size(); ++i) {
        out[i] = skeleton.joints[i].rest;
    }
    float t = time;
    if (clip.duration > 0.0f) {
        if (loop) {
            t = std::fmod(t, clip.duration);
            if (t < 0.0f) {
                t += clip.duration;
            }
        } else {
            t = std::clamp(t, 0.0f, clip.duration);
        }
    }
    for (const AnimationChannel& ch : clip.channels) {
        if (ch.jointIndex < 0 || static_cast<size_t>(ch.jointIndex) >= out.size()) {
            continue;
        }
        sampleChannel(ch, t, out[static_cast<size_t>(ch.jointIndex)]);
    }
}

void blendPoses(const Pose& a, const Pose& b, float weight, Pose& out, std::span<const float> jointWeights) {
    const size_t n = std::min(a.size(), b.size());
    out.resize(n);
    for (size_t i = 0; i < n; ++i) {
        float w = weight;
        if (!jointWeights.empty()) {
            w *= i < jointWeights.size() ? jointWeights[i] : 0.0f;
        }
        w = std::clamp(w, 0.0f, 1.0f);
        const JointPose& pa = a[i];
        const JointPose& pb = b[i];
        JointPose r;
        r.translation = glm::mix(pa.translation, pb.translation, w);
        r.rotation = slerpShortest(pa.rotation, pb.rotation, w);
        r.scale = glm::mix(pa.scale, pb.scale, w);
        out[i] = r;
    }
}

void computeSkinPalette(const Skeleton& skeleton, const Pose& local, std::vector<Mat4>& globals,
                        std::vector<Mat4>& palette) {
    const size_t n = skeleton.joints.size();
    globals.assign(n, Mat4{1.0f});
    palette.assign(n, Mat4{1.0f});
    const auto visit = [&](size_t j) {
        const Mat4 localMatrix = j < local.size() ? composeTrs(local[j]) : composeTrs(skeleton.joints[j].rest);
        const int parent = skeleton.joints[j].parent;
        const Mat4& base = parent >= 0 ? globals[static_cast<size_t>(parent)] : skeleton.rootTransform;
        globals[j] = base * localMatrix;
        palette[j] = globals[j] * skeleton.joints[j].inverseBind;
    };
    if (skeleton.order.size() == n) {
        for (int j : skeleton.order) {
            visit(static_cast<size_t>(j));
        }
    } else {
        for (size_t j = 0; j < n; ++j) { // not finalized: assume parents come first
            visit(j);
        }
    }
}

float crossfadeWeight(float elapsed, float duration) {
    if (duration <= 0.0f) {
        return 1.0f;
    }
    const float x = std::clamp(elapsed / duration, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

void AnimationPlayer::play(const AnimationClip* clip, float fadeSeconds, bool loop, float speed, float startTime) {
    if (fadeSeconds > 0.0f) {
        previous_ = current_;
        fadeElapsed_ = 0.0f;
        fadeDuration_ = fadeSeconds;
    } else {
        previous_ = {};
        fadeElapsed_ = 0.0f;
        fadeDuration_ = 0.0f;
    }
    current_ = {clip, startTime, speed, loop};
}

void AnimationPlayer::advance(Track& track, float dt) {
    if (!track.clip) {
        return;
    }
    track.time += dt * track.speed;
    const float duration = track.clip->duration;
    if (duration <= 0.0f) {
        track.time = 0.0f;
    } else if (track.loop) {
        track.time = std::fmod(track.time, duration);
        if (track.time < 0.0f) {
            track.time += duration;
        }
    } else {
        track.time = std::clamp(track.time, 0.0f, duration);
    }
}

void AnimationPlayer::update(float dt) {
    advance(current_, dt);
    if (fadeDuration_ > 0.0f) {
        advance(previous_, dt);
        fadeElapsed_ += dt;
        if (fadeElapsed_ >= fadeDuration_) {
            previous_ = {};
            fadeElapsed_ = 0.0f;
            fadeDuration_ = 0.0f;
        }
    }
}

void AnimationPlayer::sampleTrack(const Skeleton& skeleton, const Track& track, Pose& out) {
    if (track.clip) {
        sampleClip(skeleton, *track.clip, track.time, track.loop, out);
    } else {
        out = skeleton.restPose();
    }
}

void AnimationPlayer::evaluate(const Skeleton& skeleton, Pose& out) {
    sampleTrack(skeleton, current_, out);
    if (fadeDuration_ > 0.0f) {
        sampleTrack(skeleton, previous_, scratch_);
        blendPoses(scratch_, out, blendWeight(), out);
    }
}

float AnimationPlayer::normalizedTime() const {
    if (!current_.clip || current_.clip->duration <= 0.0f) {
        return 0.0f;
    }
    return current_.time / current_.clip->duration;
}

bool AnimationPlayer::finished() const {
    return current_.clip && !current_.loop && current_.time >= current_.clip->duration - 1.0e-4f;
}

} // namespace nu
