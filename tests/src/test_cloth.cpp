#include "cloth_sim.hpp"

#include <nu/assets/gltf_loader.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>

TEST_CASE("Scoriath's cloth hangs, trails and stays out of his legs") {
    const auto data = nu::loadGltf(std::filesystem::path(NU_TEST_SOURCE_DIR) / "assets/models/character/chr_scoriath.glb");
    REQUIRE(data);
    nine::ClothSim cloth;
    cloth.load(data->skeleton);
    REQUIRE_FALSE(cloth.empty());

    const auto bone = [&](const char* name) {
        return nu::Vec3{glm::inverse(data->skeleton.joints[static_cast<size_t>(data->skeleton.find(name))].inverseBind)[3]};
    };
    constexpr float kDt = 1.0f / 60.0f;
    constexpr float kFloor = 0.0f;
    float deepest = 0.0f;
    float longest = 0.0f;
    bool finite = true;
    nu::Vec3 at{0.0f};
    // Ten seconds of the worst: a sprint that turns and stops dead, with the thighs swinging through.
    for (int i = 0; i < 600; ++i) {
        const float t = static_cast<float>(i) * kDt;
        const float run = std::fmod(t, 3.0f) < 2.0f ? 1.0f : 0.0f;
        const float turn = t * 1.5f;
        at += nu::Vec3{std::sin(turn), 0.0f, std::cos(turn)} * (16.0f * run * kDt);
        const nu::Mat4 hips = glm::rotate(glm::translate(nu::Mat4{1.0f}, at), turn, nu::Vec3{0.0f, 1.0f, 0.0f});
        std::array<nine::ClothCapsule, 2> legs{};
        for (size_t s = 0; s < 2; ++s) {
            const nu::Vec3 hip = bone(s == 0 ? "thigh_l" : "thigh_r");
            const nu::Vec3 knee = bone(s == 0 ? "calf_l" : "calf_r");
            const float swing = 0.6f * run * std::sin(t * 7.8f + static_cast<float>(s) * 3.14f);
            const nu::Vec3 bent = hip + nu::Vec3{glm::rotate(nu::Mat4{1.0f}, swing, nu::Vec3{1.0f, 0.0f, 0.0f}) * nu::Vec4{knee - hip, 0.0f}};
            const nu::Vec3 upper = glm::mix(hip, bent, 0.25f);
            legs[s] = {nu::Vec3{hips * nu::Vec4{upper, 1.0f}}, nu::Vec3{hips * nu::Vec4{bent, 1.0f}}, 0.16f, 0.12f, s == 0 ? 1.0f : -1.0f};
        }
        cloth.step(kDt, hips, legs, kFloor);
        for (const auto& p : cloth.points()) {
            finite = finite && std::isfinite(p.position.x) && std::isfinite(p.position.y) && std::isfinite(p.position.z);
            const nu::Vec3 anchor = cloth.points()[static_cast<size_t>(p.anchor)].position;
            longest = std::max(longest, glm::length(p.position - anchor) - p.reach * 1.1f);
            for (const auto& leg : legs) {
                const nu::Vec3 axis = leg.b - leg.a;
                const float u = std::clamp(glm::dot(p.position - leg.a, axis) / glm::dot(axis, axis), 0.0f, 1.0f);
                const float gap = glm::length(p.position - (leg.a + axis * u)) - glm::mix(leg.radiusA, leg.radiusB, u);
                if (p.row > 0) {
                    deepest = std::min(deepest, gap);
                }
            }
        }
    }
    CHECK(finite);
    CHECK(longest < 0.03f);  // it never stretches away from the belt
    CHECK(deepest > -0.05f); // nor sinks into a leg further than the cloth is thick
}
