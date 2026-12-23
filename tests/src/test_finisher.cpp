#include "finisher.hpp"

#include "enemy_clips.hpp"
#include "nu/assets/gltf_loader.hpp"
#include "nu/assets/skinning.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <optional>
#include <vector>

namespace {
using namespace nine;

constexpr nu::Vec3 kForward{0.0f, 0.0f, 1.0f};

Enemy imp(float x, float z, float hp = 20.0f) {
    Enemy e;
    e.position = {x, 0.0f, z};
    e.hp = hp;
    return e;
}

int pick(const std::vector<Enemy>& enemies, bool clear = true) {
    return pickFinisherTarget(enemies, nu::Vec3{0.0f}, kForward, FinisherTuning{}, [clear](const Enemy&) { return clear; });
}

TEST_CASE("Only a badly hurt Imp that stands free can be finished") {
    const FinisherTuning t;
    Enemy e = imp(0.0f, 2.0f, 130.0f * t.healthFraction);
    CHECK(finisherWeak(e, t));
    e.hp += 1.0f;
    CHECK_FALSE(finisherWeak(e, t));
    e.hp = 20.0f;
    e.type = EnemyType::Hellhound;
    CHECK_FALSE(finisherWeak(e, t));
    e.type = EnemyType::Imp;
    e.riseTimer = 0.1f;
    CHECK_FALSE(finisherWeak(e, t));
    e.riseTimer = 0.0f;
    e.finisherTime = 0.0f; // already in his hand
    CHECK(e.held());
    CHECK_FALSE(finisherWeak(e, t));
    e.alive = false;
    CHECK_FALSE(e.held());
    CHECK_FALSE(finisherWeak(e, t));
}

TEST_CASE("Three fireballs, or two of the ultimate's, make an Imp ripe; one fewer does not") {
    const Tuning t;
    Enemy e;
    const auto after = [&](float damage, int hits) {
        e.hp = e.maxHp - damage * static_cast<float>(hits);
        return finisherWeak(e, t.finisher);
    };
    e.maxHp = t.enemies[static_cast<size_t>(EnemyType::Imp)].maxHp;
    CHECK(after(t.player.fireball.damage, 3));
    CHECK_FALSE(after(t.player.fireball.damage, 2));
    CHECK(after(t.abilities.ultimate.fireballDamage, 2));
    CHECK_FALSE(after(t.abilities.ultimate.fireballDamage, 1));
}

TEST_CASE("The finisher takes the Imp in reach that he is aiming at") {
    const FinisherTuning t;
    CHECK(pick({}) == -1);
    CHECK(pick({imp(0.0f, t.reach - 0.05f)}) == 0);
    CHECK(pick({imp(0.0f, t.reach + 0.05f)}) == -1);
    CHECK(pick({imp(0.0f, -1.5f)}) == -1); // behind him
    CHECK(pick({imp(0.0f, 0.0f)}) == 0);   // inside him
    CHECK(pick({imp(0.0f, 2.0f)}, false) == -1);
    CHECK(pick({imp(0.0f, 2.0f, 130.0f), imp(0.0f, 3.0f)}) == 1);
    CHECK(pick({imp(0.0f, 3.0f), imp(0.0f, 1.5f)}) == 1);
    CHECK(pick({imp(1.6f, 1.6f), imp(0.0f, 3.0f)}) == 1); // a little further off, but in his sights
    Enemy above = imp(0.0f, 2.0f);
    above.position.y = 0.6f; // up the steepest ramp
    CHECK(pick({above}) == 0);
    above.position.y = 1.6f; // on the lowest terrace, even from as far off as he can
    CHECK(pick({above}) == -1);
    above.position.z = t.reach;
    CHECK(pick({above}) == -1);
}

TEST_CASE("The HP comes back with his max HP, over time, and exactly once") {
    const FinisherTuning t;
    CHECK(finisherHeal(1000.0f, t).left == doctest::Approx(2.0f * finisherHeal(500.0f, t).left));
    Regen r = finisherHeal(620.0f, t);
    const float whole = r.left;
    CHECK(whole == doctest::Approx(620.0f * t.healFraction));
    float got = 0.0f;
    int ticks = 0;
    while (r.left > 0.0f && ticks < 600) {
        got += r.step(1.0f / 60.0f);
        ++ticks;
    }
    CHECK(got == doctest::Approx(whole));
    CHECK(static_cast<float>(ticks) / 60.0f == doctest::Approx(t.healSeconds).epsilon(0.05));
    CHECK(r.step(1.0f) == 0.0f);
}

TEST_CASE("The camera is back behind him by the time he can aim again") {
    CHECK(finisherView(0.0f) == 0.0f);
    CHECK(finisherView(kFinisherBlow) == doctest::Approx(1.0f));
    CHECK(finisherView(kFinisherSlam) == doctest::Approx(1.0f));
    CHECK(finisherView(kFinisherFree) == doctest::Approx(0.0f));
}

TEST_CASE("A finished Imp plays its half of the clips, alive and dead, then lies and sinks") {
    Enemy e;
    e.finisherTime = 0.3f;
    CHECK(enemyClipPhase(e, EnemyArchetype{}, 0.0f, false, 1.0f).name == "finished");
    e.alive = false;
    e.finisherTime = kFinisherSlam;
    CHECK(enemyClipPhase(e, EnemyArchetype{}, 0.0f, false, 1.0f).name == "finished");
    CHECK(enemyClipPhase(e, EnemyArchetype{}, 0.0f, false, 1.0f).phase == doctest::Approx(kFinisherSlam / kFinisherSeconds));
    e.finisherTime = 9.0f;
    CHECK(enemyClipPhase(e, EnemyArchetype{}, 0.0f, false, 1.0f).phase == 1.0f);
    e.finisherTime = -1.0f; // he dropped it
    CHECK(enemyClipPhase(e, EnemyArchetype{}, 0.0f, false, 1.0f).name == "death");
}

/// One clip of a creature, sampled.
struct Sampled {
    std::optional<nu::GltfSceneData> data;
    const nu::AnimationClip* clip = nullptr;
    nu::Pose pose;
    std::vector<nu::Mat4> globals, palette;

    Sampled(const char* model, const char* name) {
        data = nu::loadGltf(std::filesystem::path(NU_TEST_SOURCE_DIR) / "assets/models/character" / model);
        REQUIRE(data);
        const auto it = std::find_if(data->animations.begin(), data->animations.end(), [&](const auto& c) { return c.name == name; });
        REQUIRE(it != data->animations.end());
        clip = &*it;
    }
    const nu::Mat4& at(float t, const char* joint, bool skin) {
        nu::sampleClip(data->skeleton, *clip, t, false, pose);
        nu::computeSkinPalette(data->skeleton, pose, globals, palette);
        const int j = data->skeleton.find(joint);
        REQUIRE(j >= 0);
        return (skin ? palette : globals)[static_cast<size_t>(j)];
    }
};

TEST_CASE("Both arms stay outside the Imp's torso throughout the finisher") {
    Sampled imp("chr_imp.glb", "finished");
    for (int frame = 0; frame <= static_cast<int>(std::round(imp.clip->duration * 60)); ++frame) {
        CAPTURE(frame);
        imp.at(static_cast<float>(frame) / 60.0f, "pelvis", false);
        const auto joint = [&](const char* name) {
            const int index = imp.data->skeleton.find(name);
            REQUIRE(index >= 0);
            return nu::Vec3{imp.globals[static_cast<size_t>(index)][3]};
        };
        for (auto arm : {"lowerarm_l", "lowerarm_r", "hand_l", "hand_r", "middle_02_l", "middle_02_r"}) {
            CAPTURE(arm);
            for (auto torso : {"pelvis", "spine_01", "spine_02", "spine_03", "neck_01", "Head"}) {
                CHECK(glm::distance(joint(arm), joint(torso)) > 0.26f);
            }
        }
    }
}

TEST_CASE("The two halves fit: the Imp's throat stays in his hand from the grab to the slam") {
    Sampled his("chr_scoriath.glb", "finisher");
    Sampled its("chr_imp.glb", "finished");
    CHECK(his.clip->duration == doctest::Approx(kFinisherSeconds).epsilon(0.02));
    CHECK(its.clip->duration == doctest::Approx(kFinisherSeconds).epsilon(0.02));
    // It stands an arm's length in front of him, face to face.
    const nu::Mat4 facing = glm::rotate(glm::translate(nu::Mat4{1.0f}, nu::Vec3{0.0f, 0.0f, kFinisherGap}), 3.14159265f,
                                        nu::Vec3{0.0f, 1.0f, 0.0f});
    for (float t = kFinisherGrab + 0.03f; t <= kFinisherSlam + 0.05f; t += 0.05f) {
        CAPTURE(t);
        const nu::Vec3 grip{his.at(t, "hand_l", false) * nu::Vec4{kFinisherGrip, 1.0f}};
        const nu::Vec3 throat{facing * its.at(t, "spine_03", true) * nu::Vec4{kFinisherThroat, 1.0f}};
        CHECK(glm::length(grip - throat) < 0.03f);
    }
}

} // namespace
