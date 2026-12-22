#pragma once

#include "nu/math/math.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace nu {

/// CPU-side skeletal animation: clips are sampled into local joint poses, blended, then turned
/// into a skin palette (global * inverseBind) that the skinned pipeline reads per draw.
/// See docs/CHARACTERS.md.

/// Parent-relative joint transform.
struct JointPose {
    Vec3 translation{0.0f};
    Quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    Vec3 scale{1.0f};
};
using Pose = std::vector<JointPose>;

struct SkeletonJoint {
    std::string name;
    int parent = -1; ///< Index into Skeleton::joints; -1 for a root joint.
    Mat4 inverseBind{1.0f};
    JointPose rest{}; ///< Node transform in the file; used where a clip has no channel.
};

struct Skeleton {
    std::vector<SkeletonJoint> joints;
    /// Transform of the non-joint ancestors above the root joints (e.g. an armature node).
    Mat4 rootTransform{1.0f};
    /// Joint indices ordered parents-first. Built by finalize().
    std::vector<int> order;

    /// Builds `order`. Call after filling `joints`.
    void finalize();
    [[nodiscard]] int find(std::string_view name) const;
    [[nodiscard]] Pose restPose() const;
};

struct AnimationChannel {
    enum class Path : uint8_t { Translation, Rotation, Scale };
    enum class Interpolation : uint8_t { Linear, Step, CubicSpline };

    int jointIndex = -1;
    Path path = Path::Translation;
    Interpolation interpolation = Interpolation::Linear;
    std::vector<float> times;
    /// 3 floats per key for T/S, 4 (x, y, z, w) for rotation. Cubic spline stores
    /// (in-tangent, value, out-tangent) per key; only the value is used.
    std::vector<float> values;
};

struct AnimationClip {
    std::string name;
    float duration = 0.0f;
    std::vector<AnimationChannel> channels;
};

/// Samples `clip` at `time` (wrapped when `loop`, clamped to the last key otherwise) on top of
/// the rest pose: linear for translation/scale, shortest-path slerp for rotation.
void sampleClip(const Skeleton& skeleton, const AnimationClip& clip, float time, bool loop, Pose& out);

/// out[i] = mix(a[i], b[i], weight * jointWeights[i]). Empty `jointWeights` means 1 for every
/// joint. `out` may alias `a` or `b`.
void blendPoses(const Pose& a, const Pose& b, float weight, Pose& out, std::span<const float> jointWeights = {});

/// Model-space joint matrices and the GPU skin palette (global * inverseBind).
void computeSkinPalette(const Skeleton& skeleton, const Pose& local, std::vector<Mat4>& globals,
                        std::vector<Mat4>& palette);

/// Weight of the incoming clip `elapsed` seconds into a `duration` crossfade (smoothstep, 0..1).
[[nodiscard]] float crossfadeWeight(float elapsed, float duration);

/// Plays one clip at a time, crossfading from the previous one.
class AnimationPlayer {
public:
    /// Starts `clip` (null = rest pose), fading from whatever is playing over `fadeSeconds`.
    void play(const AnimationClip* clip, float fadeSeconds = 0.15f, bool loop = true, float speed = 1.0f,
              float startTime = 0.0f);
    void update(float dt);
    void setSpeed(float speed) { current_.speed = speed; }
    [[nodiscard]] float speed() const { return current_.speed; }
    /// Writes the blended local pose (rest pose when nothing plays).
    void evaluate(const Skeleton& skeleton, Pose& out);

    [[nodiscard]] const AnimationClip* clip() const { return current_.clip; }
    [[nodiscard]] float time() const { return current_.time; }
    /// 0..1 through the current clip (wraps for looping clips).
    [[nodiscard]] float normalizedTime() const;
    /// True once a non-looping clip has reached its end.
    [[nodiscard]] bool finished() const;
    /// Weight of the current clip against the previous one (1 when no fade is running).
    [[nodiscard]] float blendWeight() const { return crossfadeWeight(fadeElapsed_, fadeDuration_); }

private:
    struct Track {
        const AnimationClip* clip = nullptr;
        float time = 0.0f;
        float speed = 1.0f;
        bool loop = true;
    };
    static void advance(Track& track, float dt);
    static void sampleTrack(const Skeleton& skeleton, const Track& track, Pose& out);

    Track current_{};
    Track previous_{};
    float fadeElapsed_ = 0.0f;
    float fadeDuration_ = 0.0f;
    Pose scratch_;
};

} // namespace nu
