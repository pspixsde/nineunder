#include "nu/assets/skinning.hpp"

#include <doctest/doctest.h>

#include <cmath>
#include <vector>

namespace {

nu::AnimationChannel translationChannel(int joint, std::vector<float> times, std::vector<float> values) {
    nu::AnimationChannel ch;
    ch.jointIndex = joint;
    ch.path = nu::AnimationChannel::Path::Translation;
    ch.times = std::move(times);
    ch.values = std::move(values);
    return ch;
}

nu::Skeleton singleJoint() {
    nu::Skeleton s;
    s.joints.resize(1);
    s.joints[0].name = "root";
    s.finalize();
    return s;
}

/// Clip moving joint 0 from x = 0 to x = `x1` over one second.
nu::AnimationClip slide(float x1) {
    nu::AnimationClip clip;
    clip.name = "slide";
    clip.duration = 1.0f;
    clip.channels.push_back(translationChannel(0, {0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, x1, 0.0f, 0.0f}));
    return clip;
}

} // namespace

TEST_CASE("sampleClip interpolates translation and slerps rotation") {
    const nu::Skeleton skeleton = singleJoint();
    nu::AnimationClip clip = slide(2.0f);

    nu::AnimationChannel rot;
    rot.jointIndex = 0;
    rot.path = nu::AnimationChannel::Path::Rotation;
    rot.times = {0.0f, 1.0f};
    const float s = std::sin(glm::radians(45.0f)); // 90 degrees about Y, stored x y z w
    rot.values = {0.0f, 0.0f, 0.0f, 1.0f, 0.0f, s, 0.0f, s};
    clip.channels.push_back(rot);

    nu::Pose pose;
    nu::sampleClip(skeleton, clip, 0.5f, false, pose);
    REQUIRE(pose.size() == 1);
    CHECK(pose[0].translation.x == doctest::Approx(1.0f));
    CHECK(glm::degrees(glm::angle(pose[0].rotation)) == doctest::Approx(45.0f).epsilon(0.001));

    // Non-looping clips clamp; looping clips wrap.
    nu::sampleClip(skeleton, clip, 3.0f, false, pose);
    CHECK(pose[0].translation.x == doctest::Approx(2.0f));
    nu::sampleClip(skeleton, clip, 1.25f, true, pose);
    CHECK(pose[0].translation.x == doctest::Approx(0.5f));
}

TEST_CASE("joints without a channel keep their rest pose") {
    nu::Skeleton skeleton;
    skeleton.joints.resize(2);
    skeleton.joints[1].parent = 0;
    skeleton.joints[1].rest.translation = {0.0f, 1.5f, 0.0f};
    skeleton.finalize();

    nu::Pose pose;
    nu::sampleClip(skeleton, slide(1.0f), 0.5f, true, pose);
    CHECK(pose[1].translation.y == doctest::Approx(1.5f));
}

TEST_CASE("crossfade weights and the animation player") {
    CHECK(nu::crossfadeWeight(0.0f, 1.0f) == doctest::Approx(0.0f));
    CHECK(nu::crossfadeWeight(0.5f, 1.0f) == doctest::Approx(0.5f));
    CHECK(nu::crossfadeWeight(1.0f, 1.0f) == doctest::Approx(1.0f));
    CHECK(nu::crossfadeWeight(0.25f, 1.0f) < 0.25f); // eased in
    CHECK(nu::crossfadeWeight(0.3f, 0.0f) == doctest::Approx(1.0f));

    const nu::Skeleton skeleton = singleJoint();
    nu::AnimationClip still = slide(0.0f);
    nu::AnimationClip moved;
    moved.duration = 1.0f;
    moved.channels.push_back(translationChannel(0, {0.0f, 1.0f}, {4.0f, 0.0f, 0.0f, 4.0f, 0.0f, 0.0f}));

    nu::AnimationPlayer player;
    player.play(&still, 0.0f);
    player.play(&moved, 1.0f);
    player.update(0.5f);
    CHECK(player.blendWeight() == doctest::Approx(0.5f));
    nu::Pose pose;
    player.evaluate(skeleton, pose);
    CHECK(pose[0].translation.x == doctest::Approx(2.0f));

    player.update(0.6f);
    CHECK(player.blendWeight() == doctest::Approx(1.0f));
    player.evaluate(skeleton, pose);
    CHECK(pose[0].translation.x == doctest::Approx(4.0f));

    nu::AnimationPlayer once;
    once.play(&moved, 0.0f, false);
    once.update(2.0f);
    CHECK(once.finished());
    CHECK(once.time() == doctest::Approx(1.0f));
}

TEST_CASE("blendPoses honours per-joint weights") {
    nu::Pose a(2);
    nu::Pose b(2);
    b[0].translation = {2.0f, 0.0f, 0.0f};
    b[1].translation = {2.0f, 0.0f, 0.0f};
    const std::vector<float> mask = {0.0f, 1.0f};
    nu::Pose out;
    nu::blendPoses(a, b, 0.5f, out, mask);
    CHECK(out[0].translation.x == doctest::Approx(0.0f));
    CHECK(out[1].translation.x == doctest::Approx(1.0f));
}

TEST_CASE("skin palette is identity in the bind pose") {
    nu::Skeleton skeleton;
    skeleton.joints.resize(3);
    skeleton.rootTransform = glm::rotate(nu::Mat4{1.0f}, glm::radians(30.0f), nu::Vec3{0.0f, 1.0f, 0.0f});
    skeleton.joints[0].rest.translation = {0.0f, 1.0f, 0.0f};
    skeleton.joints[1].parent = 0;
    skeleton.joints[1].rest.translation = {0.0f, 0.5f, 0.0f};
    skeleton.joints[1].rest.rotation = glm::angleAxis(glm::radians(20.0f), nu::Vec3{1.0f, 0.0f, 0.0f});
    // Child listed before its parent on purpose: finalize() must order parents first.
    std::swap(skeleton.joints[1], skeleton.joints[2]);
    skeleton.joints[2].parent = 0;
    skeleton.joints[1].parent = 2;
    skeleton.joints[1].rest.translation = {0.2f, 0.3f, 0.0f};
    skeleton.finalize();

    std::vector<nu::Mat4> globals;
    std::vector<nu::Mat4> palette;
    nu::computeSkinPalette(skeleton, skeleton.restPose(), globals, palette);
    for (size_t j = 0; j < skeleton.joints.size(); ++j) {
        skeleton.joints[j].inverseBind = glm::inverse(globals[j]);
    }
    nu::computeSkinPalette(skeleton, skeleton.restPose(), globals, palette);
    for (const nu::Mat4& m : palette) {
        for (int c = 0; c < 4; ++c) {
            for (int r = 0; r < 4; ++r) {
                CHECK(m[c][r] == doctest::Approx(c == r ? 1.0f : 0.0f).epsilon(1e-4));
            }
        }
    }
    // The grandchild's global includes the root transform and both parents.
    const nu::Vec3 tip{globals[1][3]};
    const nu::Mat4 chain = skeleton.rootTransform * glm::translate(nu::Mat4{1.0f}, nu::Vec3{0.0f, 1.5f, 0.0f}) *
                           glm::mat4_cast(skeleton.joints[2].rest.rotation);
    const nu::Vec3 expected{chain * nu::Vec4{0.2f, 0.3f, 0.0f, 1.0f}};
    CHECK(tip.x == doctest::Approx(expected.x).epsilon(1e-4));
    CHECK(tip.y == doctest::Approx(expected.y).epsilon(1e-4));
    CHECK(tip.z == doctest::Approx(expected.z).epsilon(1e-4));
}
