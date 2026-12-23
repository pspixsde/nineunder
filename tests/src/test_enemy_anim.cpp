#include "enemy_clips.hpp"

#include "nu/assets/gltf_loader.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>

namespace {
using namespace nine;

TEST_CASE("Enemy cues follow the simulation timers, including the direction lock") {
    Enemy e;
    e.type = EnemyType::Hellhound;
    auto a = defaultEnemyArchetypes()[1];
    const auto sample = [&] { return enemyClipPhase(e, a, 6.4f, false, 0.9f); };
    e.windingUp = true;
    for (float duration : {0.55f, 1.2f}) {
        a.windupDuration = duration;
        for (float t : {0.0f, 0.7f, 1.0f}) {
            e.windupTimer = duration * (1.0f - t);
            CHECK(sample().name == "growl");
            CHECK(sample().phase == doctest::Approx(t));
        }
    }
    e.windingUp = false;
    e.ai = EnemyAiState::Lunge;
    e.lungeTimer = a.lungeDuration * 0.25f;
    CHECK(sample().name == "lunge");
    CHECK(sample().phase == doctest::Approx(0.75f));
    e.ai = EnemyAiState::Recover;
    e.recoverTimer = a.lungeRecover * 0.5f;
    CHECK(sample().name == "recover");
    CHECK(sample().phase == doctest::Approx(0.5f));
    e.staggerTimer = e.staggerDuration = 0.5f;
    CHECK(sample().name == "hit");
    e.type = EnemyType::Imp;
    e.ai = EnemyAiState::Chase;
    CHECK(sample().name == "stagger");
    e.staggerTimer = 0.0f;
    e.windingUp = true;
    CHECK(sample().name == "spit_windup");
    e.windingUp = false;
    e.spitTimer = kSpitRecoil;
    CHECK(sample().name == "spit");
    CHECK(sample().phase == 0.0f);
    e.riseTimer = a.riseDuration * 0.75f;
    CHECK(sample().name == "rise");
    CHECK(sample().phase == doctest::Approx(0.25f));
}

TEST_CASE("Locomotion matches plant speed and the Imp backs away on its own clip") {
    Enemy e;
    const auto types = defaultEnemyArchetypes();
    const auto sample = [&](float speed, bool back = false) {
        return enemyClipPhase(e, types[static_cast<size_t>(e.type)], speed, back, 1.0f);
    };
    CHECK(sample(0).name == "idle");
    CHECK(sample(1.7f).name == "walk");
    CHECK(sample(1.7f).rate == doctest::Approx(1.0f));
    CHECK(sample(2.1f, true).name == "back");
    CHECK(sample(2.1f, true).rate == doctest::Approx(1.0f));
    CHECK(sample(4.6f).name == "run");
    CHECK(sample(4.6f).rate == doctest::Approx(1.0f));
    e.type = EnemyType::Hellhound;
    CHECK(sample(2.6f).name == "trot");
    CHECK(sample(2.6f).rate == doctest::Approx(1.0f));
    CHECK(sample(6.4f).name == "gallop");
    CHECK(sample(6.4f).rate == doctest::Approx(1.0f));
    e.yawRate = -1.74533f; // on the spot, to its right: the same steps backwards
    CHECK(sample(0.1f).name == "turn");
    CHECK(sample(0.1f).rate == doctest::Approx(-1.0f));
    CHECK(sample(6.4f).name == "gallop");
    e.yawRate = 0.0f;
    CHECK(sample(0.1f).name == "idle");
    e.type = EnemyType::Brute;
    CHECK(sample(1.3f).name == "walk");
    CHECK(sample(1.3f).rate == doctest::Approx(1.0f));
    CHECK(sample(3.6f).name == "stride");
    CHECK(sample(3.6f).rate == doctest::Approx(1.0f));
    e.yawRate = 1.74533f;
    CHECK(sample(0.1f).name == "turn");
    CHECK(sample(0.1f).rate == doctest::Approx(1.0f));
}

TEST_CASE("The Brute's slam runs wind-up, blow and recovery on the simulation timers") {
    Enemy e;
    e.type = EnemyType::Brute;
    const auto a = defaultEnemyArchetypes()[static_cast<size_t>(EnemyType::Brute)];
    const auto sample = [&] { return enemyClipPhase(e, a, 0.0f, false, 2.0f); };
    e.windingUp = true;
    e.windupTimer = a.windupDuration * 0.5f;
    CHECK(sample().name == "slam_windup");
    CHECK(sample().phase == doctest::Approx(0.5f));
    e.windingUp = false;
    e.ai = EnemyAiState::Lunge;
    e.lungeTimer = a.lungeDuration * 0.25f;
    CHECK(sample().name == "slam");
    CHECK(sample().phase == doctest::Approx(0.75f));
    e.ai = EnemyAiState::Recover;
    e.recoverTimer = a.lungeRecover;
    CHECK(sample().name == "recover");
    CHECK(sample().phase == doctest::Approx(0.0f));
    e.staggerTimer = e.staggerDuration = 0.5f;
    CHECK(sample().name == "stagger");
}

TEST_CASE("A falling or sinking corpse never holds the wave open") {
    std::array<Enemy, 1> enemies{};
    Enemy& e = enemies[0];
    CHECK(anyEnemyAlive(enemies));
    e.alive = false;
    e.windingUp = true;
    for (float t : {0.0f, 0.4f, 1.5f, 2.4f, 3.0f}) {
        e.deathTime = t;
        CHECK_FALSE(anyEnemyAlive(enemies));
        const auto phase = enemyClipPhase(e, EnemyArchetype{}, 1.0f, false, 1.0f);
        CHECK(phase.name == "death");
        CHECK(phase.phase == doctest::Approx(std::min(t, 1.0f)));
    }
    CHECK(corpseSinkPhase(1.9f, 1, 1, 0.8f) == 0.0f);
    CHECK(corpseSinkPhase(2.4f, 1, 1, 0.8f) == doctest::Approx(0.5f));
    CHECK(corpseSinkPhase(3, 1, 1, 0.8f) == 1.0f);
    CHECK(corpseSinkPhase(-1, 1, 1, 0.8f) == 1.0f);
    CHECK(corpseSinkPhase(2, 1, 1, 0) == 1.0f);
}

TEST_CASE("Creature GLBs have a skin and playable clips") {
    for (const auto& a : defaultEnemyArchetypes()) {
        CAPTURE(a.id);
        const auto data = nu::loadGltf(std::filesystem::path(NU_TEST_SOURCE_DIR) / "assets" / a.model);
        REQUIRE(data);
        REQUIRE(data->skeleton.find("jaw") >= 0);
        const auto checkClip = [&](std::string_view name) {
            CAPTURE(name);
            const auto it = std::find_if(data->animations.begin(), data->animations.end(),
                                         [&](const auto& clip) { return clip.name == name; });
            REQUIRE(it != data->animations.end());
            CHECK(it->duration > 0.0f);
            CHECK_FALSE(it->channels.empty());
        };
        for (auto n : {"idle", "hit", "death", "rise"}) {
            checkClip(n);
        }
        if (a.attack == EnemyAttack::RangedSpit) {
            nu::Vec3 release{0.0f}, recoil{0.0f};
            for (const auto& clip : data->animations) {
                if (clip.name == "spit" || clip.name == "spit_windup") {
                    nu::Pose pose;
                    std::vector<nu::Mat4> globals, palette;
                    const bool windup = clip.name == "spit_windup";
                    nu::sampleClip(data->skeleton, clip, windup ? clip.duration : 0.0f, false, pose);
                    nu::computeSkinPalette(data->skeleton, pose, globals, palette);
                    const auto jaw = static_cast<size_t>(data->skeleton.find("jaw"));
                    (windup ? release : recoil) = nu::Vec3{palette[jaw] * kImpLip};
                }
            }
            CHECK(glm::length(release - recoil) < 0.001f);
            // The retch drops the mouth from 1.43 m to 1.15 m; keep the release well above the knees.
            CHECK(release.y > 0.85f);
            CHECK(release.y < 1.55f);
            CHECK(release.z > 0.1f);
            for (auto n : {"walk", "run", "back", "spit_windup", "spit", "stagger", "finished"}) {
                checkClip(n);
            }
        } else if (a.attack == EnemyAttack::MeleeSlam) {
            for (auto n : {"walk", "stride", "turn", "slam_windup", "slam", "recover", "stagger"}) {
                checkClip(n);
            }
            // The coffin lands where slamDown() hits: on the floor, its far end at slamReach.
            const int coffin = data->skeleton.find("coffin");
            REQUIRE(coffin >= 0);
            const auto joint = static_cast<size_t>(coffin);
            for (const auto& clip : data->animations) {
                if (clip.name != "slam" && clip.name != "recover") {
                    continue;
                }
                CAPTURE(clip.name);
                nu::Pose pose;
                std::vector<nu::Mat4> globals, palette;
                nu::sampleClip(data->skeleton, clip, clip.name == "slam" ? clip.duration : 0.0f, false, pose);
                nu::computeSkinPalette(data->skeleton, pose, globals, palette);
                const nu::Vec3 bar{globals[joint][3]};
                const nu::Vec3 foot{globals[joint] * nu::Vec4{0.0f, -1.86f, 0.0f, 1.0f}};
                CHECK(bar.y < 0.6f);
                CHECK(foot.y < 0.35f);
                CHECK(foot.z == doctest::Approx(a.slamReach).epsilon(0.15));
                CHECK(std::abs(foot.x) < a.slamRadius);
            }
        } else {
            for (auto n : {"trot", "gallop", "turn", "growl", "lunge", "recover"}) {
                checkClip(n);
            }
        }
    }
}
} // namespace
