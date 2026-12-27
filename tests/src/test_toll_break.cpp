#include "breakables.hpp"
#include "toll_break.hpp"

#include "nu/assets/gltf_loader.hpp"
#include "nu/assets/skinning.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <vector>

namespace {
using namespace nine;

TEST_CASE("A toll stone heats from his hands outward, comes apart and bursts, in that order") {
    CHECK(kTollPlant < kTollLeft);
    CHECK(kTollRight < kTollSunk);
    CHECK(kTollSwell < kTollBurst);
    float last = 0.0f;
    for (float t = 0.0f; t < kTollBurst; t += 1.0f / 60.0f) {
        CAPTURE(t);
        CHECK(tollHeat(t) >= last);
        last = tollHeat(t);
        for (int turns = 0; turns < 3; ++turns) {
            for (int ring = 0; ring < 3; ++ring) {
                CHECK((ring == 0 || tollCrack(t, turns, ring) <= tollCrack(t, turns, ring - 1)));
                CHECK((turns == 0 || tollCrack(t, turns, ring) <= tollCrack(t, turns - 1, ring)));
            }
        }
    }
    CHECK(tollCrack(kTollPlant, 0, 0) == 0.0f); // nothing before his hands are in it
    CHECK(tollCrack(kTollBurst, 2, 2) > 0.95f); // all round by the time it goes
    CHECK(tollSwell(kTollSwell) == 0.0f);
    CHECK(tollSwell(kTollBurst) == doctest::Approx(1.0f));
}

TEST_CASE("The camera is beside him while the stone bursts and behind him by the time he is free") {
    CHECK(tollView(0.0f) == 0.0f);
    CHECK(tollView(kTollSunk) == doctest::Approx(1.0f));
    CHECK(tollView(kTollBurst + 0.4f) == doctest::Approx(1.0f));
    CHECK(tollView(kTollFree) == doctest::Approx(0.0f));
}

TEST_CASE("The pieces of a toll stone fly to all sides, but not into his face") {
    const nu::Vec3 him{0.6f, 0.0f, 0.8f};
    int toward = 0, sides = 0, back = 0;
    for (int i = 0; i < 360; ++i) {
        const float a = 0.0174533f * static_cast<float>(i);
        for (const float c : {-1.0f, 0.0f, 1.0f}) {
            CAPTURE(i);
            const nu::Vec3 v = tollBurst({std::cos(a), 0.3f * c, std::sin(a)}, i % 2 == 0 ? 0.5f : 0.05f, him, {c, -c, c * 0.5f});
            CHECK(v.y > 1.0f);
            const nu::Vec3 flat = glm::normalize(nu::Vec3{v.x, 0.0f, v.z});
            const float at = glm::dot(flat, him);
            CHECK(at < 0.61f);
            (at > 0.2f ? toward : at < -0.2f ? back : sides)++;
        }
    }
    CHECK(toward > 100);
    CHECK(sides > 100);
    CHECK(back > 100);
    // Straight at him, and from right in the middle.
    CHECK(glm::dot(tollBurst(him, 0.3f, him, nu::Vec3{0.0f}), him) < 0.61f * glm::length(tollBurst(him, 0.3f, him, nu::Vec3{0.0f})));
    CHECK(glm::length(tollBurst({1.0f, 0.0f, 0.0f}, 0.05f, him, nu::Vec3{0.0f})) > 1.5f * glm::length(tollBurst({1.0f, 0.0f, 0.0f}, 0.6f, him, nu::Vec3{0.0f})));
}

TEST_CASE("His clip fits the stone: palms on its side, then in it to the wrists until it bursts") {
    const auto data = nu::loadGltf(std::filesystem::path(NU_TEST_SOURCE_DIR) / "assets/models/character/chr_scoriath_moves.glb");
    REQUIRE(data);
    const auto clip = std::find_if(data->animations.begin(), data->animations.end(), [](const auto& c) { return c.name == "toll_break"; });
    REQUIRE(clip != data->animations.end());
    CHECK(clip->duration > kTollFree);
    nu::Pose pose;
    std::vector<nu::Mat4> globals, palette;
    const auto hand = [&](float t, const char* joint) {
        nu::sampleClip(data->skeleton, *clip, t, false, pose);
        nu::computeSkinPalette(data->skeleton, pose, globals, palette);
        return nu::Vec3{globals[static_cast<size_t>(data->skeleton.find(joint))][3]};
    };
    for (const char* joint : {"hand_l", "hand_r"}) { // the wrists
        CAPTURE(joint);
        CHECK(hand(kTollPlant - 0.2f, joint).z < kTollFace - 0.6f);
        CHECK(hand(kTollPlant, joint).z == doctest::Approx(kTollFace - 0.09f).epsilon(0.03));
        for (float t = kTollSunk; t <= kTollBurst; t += 0.05f) {
            CAPTURE(t);
            CHECK(hand(t, joint).z > kTollFace);
            CHECK(hand(t, joint).z < kTollFace + 0.2f);
            CHECK(hand(t, joint).y == doctest::Approx(1.2f).epsilon(0.06));
        }
        CHECK(hand(kTollBurst + 0.15f, joint).z < kTollFace - 0.3f); // out of it, thrown wide
        CHECK(std::abs(hand(kTollBurst + 0.2f, joint).x) > 0.6f);
    }
}
} // namespace
