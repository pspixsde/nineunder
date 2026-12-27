#include "enemy_clips.hpp"
#include "knockdown.hpp"
#include "encounter.hpp"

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
    CHECK(sample().name == "hatch");
    CHECK(sample().phase == doctest::Approx(0.25f));
}

TEST_CASE("Spitting keeps the release pose, then lets the legs step in the direction of travel") {
    Enemy e;
    const auto a = defaultEnemyArchetypes()[static_cast<size_t>(EnemyType::Imp)];
    const auto step = [&](float speed, bool back, float side) {
        return enemyClipPhase(e, a, speed, back, 1.0f, side);
    };
    e.spitTimer = kSpitRecoil;
    CHECK(step(4.6f, false, 0).name == "spit");
    e.spitTimer *= 0.5f;
    CHECK(step(0, false, 0).name == "spit");
    CHECK(step(4.6f, false, 0).name == "run");
    CHECK(step(2.1f, true, 0).name == "back");
    CHECK(step(1.15f, false, 1.15f).name == "sidestep");
    CHECK(step(1.15f, true, -1.0f).rate == doctest::Approx(-1.0f));
    CHECK(step(1.15f, false, -1.15f).rate == doctest::Approx(-1.0f));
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
    CHECK(sample(1.3f).rate == doctest::Approx(1.0f / 1.2f));
    CHECK(sample(3.6f).name == "stride");
    CHECK(sample(3.6f).rate == doctest::Approx(1.0f / 1.2f));
    e.yawRate = 1.74533f;
    CHECK(sample(0.1f).name == "turn");
    CHECK(sample(0.1f).rate == doctest::Approx(1.0f));
}

TEST_CASE("Larger rigs cover more ground per stride without changing their chase speed") {
    const auto types = defaultEnemyArchetypes();
    for (EnemyType type : {EnemyType::Brute, EnemyType::Warden}) {
        Enemy e;
        e.type = type;
        auto a = types[static_cast<size_t>(type)];
        const auto gait = [&] { return enemyClipPhase(e, a, a.chaseSpeed, false, 1.0f); };
        const auto base = gait();
        a.halfHeight *= 1.25f;
        CHECK(gait().name == base.name);
        CHECK(gait().rate * 1.25f == doctest::Approx(base.rate));
    }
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

TEST_CASE("The Brute's shield: its clips, and what it stops") {
    Enemy e;
    e.type = EnemyType::Brute;
    e.ai = EnemyAiState::Chase;
    const auto a = defaultEnemyArchetypes()[static_cast<size_t>(EnemyType::Brute)];
    const nu::Vec3 fromTheFront{0.0f, 0.0f, -1.0f}; // he faces +z
    CHECK_FALSE(e.shield.stops(0.0f, fromTheFront));
    e.shield = {ShieldMove::Raise, 0.5f * kShieldCovers, 1.0f};
    CHECK(enemyClipPhase(e, a, 0.0f, false, 2.1f).name == "shield_raise");
    CHECK_FALSE(e.shield.stops(0.0f, fromTheFront));
    e.shield.time = kShieldCovers;
    CHECK(e.shield.stops(0.0f, fromTheFront));
    e.shield = {ShieldMove::Up, 0.0f, 1.0f};
    CHECK(enemyClipPhase(e, a, 0.0f, false, 2.1f).name == "shield");
    CHECK(enemyClipPhase(e, a, a.shieldSpeed, false, 2.1f).name == "shield_walk");
    CHECK(enemyClipPhase(e, a, a.shieldSpeed, false, 2.1f).rate == doctest::Approx(1.0f).epsilon(0.05));
    CHECK(e.shield.stops(0.0f, fromTheFront));
    CHECK(e.shield.stops(0.0f, nu::Vec3{0.8f, -0.4f, -1.0f}));
    CHECK_FALSE(e.shield.stops(0.0f, nu::Vec3{1.0f, 0.0f, 0.0f}));  // from his side
    // A shot ends on the coffin, not on the body behind it; beside or over it, it flies on.
    const auto struck = [&](float x, float y) { return e.shield.struck({}, 0.0f, {x, y, 10.0f}, fromTheFront); };
    REQUIRE(struck(0.0f, 1.0f).has_value());
    CHECK(*struck(0.0f, 1.0f) == doctest::Approx(10.0f - kShieldAhead));
    CHECK_FALSE(struck(kShieldHalfWidth + 0.1f, 1.0f).has_value());
    CHECK_FALSE(struck(0.0f, kShieldTop + 0.1f).has_value());
    CHECK_FALSE(e.shield.struck({}, 0.0f, {0.0f, 1.0f, 1.0f}, fromTheFront).has_value()); // already behind it
    CHECK_FALSE(e.shield.stops(0.0f, nu::Vec3{0.0f, 0.0f, 1.0f}));  // from behind
    e.staggerTimer = e.staggerDuration = 0.5f;
    CHECK(enemyClipPhase(e, a, 0.0f, false, 2.1f).name == "stagger");
    e.staggerTimer = 0.0f;
    e.shield = {ShieldMove::Lower, 0.0f, 0.0f};
    CHECK(enemyClipPhase(e, a, 0.0f, false, 2.1f).name == "shield_lower");
    CHECK_FALSE(e.shield.stops(0.0f, fromTheFront));
    CHECK(a.shieldDrop < a.shieldRange); // or he would raise it and lower it on the spot
    CHECK(a.shieldDrop > a.attackRange);
}

TEST_CASE("The Brute is neutral and wants what he can pick up, but no husk with an Imp in it") {
    for (const EnemyArchetype& a : defaultEnemyArchetypes()) {
        CHECK(a.neutral == (a.attack == EnemyAttack::MeleeSlam));
    }
    CHECK(worthKeeping(MapObjectKind::Urn, 1));
    CHECK(worthKeeping(MapObjectKind::Bones, 0));
    CHECK(worthKeeping(MapObjectKind::Husk, 0));
    CHECK_FALSE(worthKeeping(MapObjectKind::Husk, kHuskFull));
    CHECK_FALSE(worthKeeping(MapObjectKind::Anchor, 0)); // the drawbridge hangs on it
    CHECK_FALSE(worthKeeping(MapObjectKind::Brazier, 0));

    Enemy e;
    e.type = EnemyType::Brute;
    e.scavenging.time = kScavengeSeconds * 0.5f;
    const auto a = defaultEnemyArchetypes()[static_cast<size_t>(EnemyType::Brute)];
    CHECK(enemyClipPhase(e, a, 0.0f, false, 2.1f).name == "scavenge");
    CHECK(enemyClipPhase(e, a, 0.0f, false, 2.1f).phase == doctest::Approx(0.5f));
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

TEST_CASE("The gate needs both Wardens, in either kill order") {
    std::array<Enemy, 3> enemies{};
    enemies[0].alive = false;
    CHECK_FALSE(wardensDefeated(enemies));
    enemies[1].type = enemies[2].type = EnemyType::Warden;
    enemies[2].warden.mirrored = true;
    for (int first : {1, 2}) {
        enemies[1].alive = enemies[2].alive = true;
        CHECK_FALSE(wardensDefeated(enemies));
        enemies[first].alive = false;
        auto& last = enemies[3 - first];
        last.windingUp = true;
        enrageSurvivor(last);
        CHECK_FALSE(last.windingUp);
        CHECK(last.warden.enraged);
        CHECK(last.warden.sweepNext);
        CHECK(enemyClipPhase(last, {}, 0, false, 1).name == "roar");
        CHECK_FALSE(wardensDefeated(enemies));
        last.alive = false;
        CHECK(wardensDefeated(enemies));
    }
}

TEST_CASE("Warden axe cues, locked direction and coverage") {
    Enemy enemy;
    enemy.type = EnemyType::Warden;
    enemy.position = {0, 0, 0};
    enemy.ai = EnemyAiState::Lunge;
    const auto arch = defaultEnemyArchetypes()[static_cast<size_t>(enemy.type)];
    for (auto blow : {AxeBlow::Chop, AxeBlow::Sweep, AxeBlow::Backhand}) {
        enemy.warden.blow = blow;
        const auto timing = axeTiming(blow);
        CHECK(timing.contact > 0);
        CHECK(timing.contact < timing.swing);
        enemy.lungeTimer = timing.swing - timing.contact;
        const auto clip = enemyClipPhase(enemy, arch, 0, false, 1);
        CHECK(clip.phase == doctest::Approx(timing.contact / timing.swing));
        CHECK(axeInReach(enemy, arch, {0, 0, 3}));
        CHECK(axeInReach(enemy, arch, {2, 0, 1}) == (blow != AxeBlow::Chop));
        CHECK_FALSE(axeInReach(enemy, arch, {0, 0, -1}));
        CHECK_FALSE(axeInReach(enemy, arch, {0, 0, 6}));
        CHECK(axeTravel(blow, 0.0f) == 0.0f);
        CHECK(axeTravel(blow, timing.swing) == 1.0f);
        CHECK(timing.until < timing.swing);
    }
}

TEST_CASE("A Warden's kick: no warning, short, and no side of him is safe") {
    const auto arch = defaultEnemyArchetypes()[static_cast<size_t>(EnemyType::Warden)];
    Enemy enemy;
    enemy.type = EnemyType::Warden;
    enemy.position = {0, 0, 0};
    enemy.ai = EnemyAiState::Lunge;
    enemy.warden.blow = AxeBlow::Kick;
    enemy.lungeTimer = axeTiming(AxeBlow::Kick).swing;
    CHECK(enemyClipPhase(enemy, arch, 0, false, 1).name == "kick");
    CHECK(axeTiming(AxeBlow::Kick).contact < 0.25f);
    CHECK(axeInReach(enemy, arch, {0, 0, arch.kickRange}));
    CHECK(axeInReach(enemy, arch, {2, 0, 0.2f}));
    CHECK(axeInReach(enemy, arch, {0, 0, -2}));
    CHECK_FALSE(axeInReach(enemy, arch, {0, 0, arch.kickRange + 0.1f}));
    CHECK(arch.kickDamage < 0.5f * arch.sweepDamage);
    CHECK(arch.kickShove > arch.kickRange);
    CHECK(arch.attackDamage > 1.5f * arch.sweepDamage); // the slow one is the one to fear
    CHECK(arch.windupDuration > 2.0f * arch.sweepWindup);
}

TEST_CASE("Thrown on his back: he flies, slides, lies there, and the clip agrees") {
    Knockdown k;
    k.metres = 7.5f;
    CHECK_FALSE(k.active());
    CHECK(knockSpeed(k) == 0.0f);
    float went = 0.0f;
    float down = 0.0f;
    for (k.time = 0.0f; k.time < kKnockFree; k.time += 1.0f / 600.0f) {
        went += knockSpeed(k) / 600.0f;
        down = k.time < kKnockDown ? went : down;
    }
    CHECK(went == doctest::Approx(k.metres).epsilon(0.01));
    CHECK(down > 0.6f * k.metres); // most of it through the air
    CHECK(knockLying(0.0f) == 0.0f);
    CHECK(knockLying(kKnockStill) == 1.0f);
    CHECK(knockLying(kKnockFree) == 0.0f);

    const auto moves = nu::loadGltf(std::filesystem::path(NU_TEST_SOURCE_DIR) / "assets/models/character/chr_scoriath_moves.glb");
    REQUIRE(moves);
    const auto clip = std::find_if(moves->animations.begin(), moves->animations.end(), [](const auto& c) { return c.name == "knockdown"; });
    REQUIRE(clip != moves->animations.end());
    CHECK(clip->duration > kKnockFree);
    CHECK(clip->duration < kKnockFree + 0.3f);
}

TEST_CASE("The twins never strike at once, and one gets round behind him") {
    const auto arch = defaultEnemyArchetypes()[static_cast<size_t>(EnemyType::Warden)];
    Enemy one, two;
    one.type = two.type = EnemyType::Warden;
    CHECK(secondsToContact(two) < 0.0f);
    CHECK(mayStrike(one, AxeBlow::Sweep, two, arch));
    two.windingUp = true;
    two.warden.blow = AxeBlow::Chop;
    two.windupTimer = windupSeconds(two, arch);
    CHECK(mayStrike(one, AxeBlow::Sweep, two, arch)); // well before it
    CHECK_FALSE(mayStrike(one, AxeBlow::Chop, two, arch));
    two.windupTimer = arch.sweepWindup;
    CHECK_FALSE(mayStrike(one, AxeBlow::Sweep, two, arch));
    CHECK(mayStrike(one, AxeBlow::Chop, two, arch)); // well after it
    CHECK(mayStrike(one, AxeBlow::Kick, two, arch)); // no wind-up: it lands first
    two.windupTimer = 0.1f;
    CHECK_FALSE(mayStrike(one, AxeBlow::Kick, two, arch));

    const nu::Vec3 target{3, 0, -2};
    const nu::Vec3 brother = target + nu::Vec3{0, 0, 3};
    nu::Vec3 self = target + nu::Vec3{0.5f, 0, 5};
    float nearest = 100.0f;
    for (int i = 0; i < 400; ++i) { // he walks to each spot he is given
        const nu::Vec3 to = flankSpot(self, brother, target, arch.ringRadius) - self;
        self += to * std::min(1.0f, 0.08f / std::max(glm::length(to), 0.0001f));
        nearest = std::min(nearest, glm::length(self - target));
    }
    CHECK(glm::dot(glm::normalize(self - target), glm::normalize(brother - target)) < -0.8f);
    CHECK(glm::length(self - target) == doctest::Approx(arch.ringRadius).epsilon(0.05));
    CHECK(nearest > 3.5f); // not through him
}

TEST_CASE("A raised lantern draws in what is shot at its bearer from the front") {
    const nu::Vec3 glass{0, 2.4f, 1.4f};
    const nu::Vec3 front{0, 0, 1};
    CHECK(lanternDraws({0, 1.8f, 7}, {0, 0, -1}, glass, front, 7));
    CHECK(lanternDraws({2, 1.8f, 7}, {0, 0, -1}, glass, front, 7));
    CHECK_FALSE(lanternDraws({0, 1.8f, 12}, {0, 0, -1}, glass, front, 7)); // not there yet
    CHECK_FALSE(lanternDraws({0, 1.8f, -5}, {0, 0, 1}, glass, front, 7));  // from behind him
    CHECK_FALSE(lanternDraws({4, 1.8f, 6}, {0, 0, -1}, glass, front, 7));  // meant for his brother
    CHECK_FALSE(lanternDraws({0, 1.8f, 6}, {0, 0, 1}, glass, front, 7));   // on its way out

    const auto arch = defaultEnemyArchetypes()[static_cast<size_t>(EnemyType::Warden)];
    Enemy enemy;
    enemy.type = EnemyType::Warden;
    enemy.warden.charge = 5;
    for (auto [move, still, walking] : {std::tuple{LanternMove::Raise, "guard_raise", "guard_raise"}, {LanternMove::Guard, "guard", "guard_walk"},
                                        {LanternMove::Lower, "guard_lower", "guard_lower"}, {LanternMove::Release, "release", "release"}}) {
        enemy.warden.lantern = move;
        CHECK(enemyClipPhase(enemy, arch, 0, false, 1).name == still);
        CHECK(enemyClipPhase(enemy, arch, arch.guardSpeed, false, 1).name == walking);
    }
    CHECK(kReleaseOut + kReleaseSpan < kRelease);
    enrageSurvivor(enemy);
    CHECK(enemy.warden.lantern == LanternMove::Down);
    CHECK(enemy.warden.charge == 5);
    CHECK(windupSeconds(enemy, arch) < arch.windupDuration);
}

TEST_CASE("Creature GLBs have a skin and playable clips") {
    const auto types = defaultEnemyArchetypes();
    std::vector<EnemyArchetype> models(types.begin(), types.end());
    auto twin = types[static_cast<size_t>(EnemyType::Warden)];
    twin.model = "models/character/chr_warden_twin.glb";
    models.push_back(twin);
    for (const auto& a : models) {
        if (a.attack == EnemyAttack::AirDive || a.attack == EnemyAttack::None) {
            continue; // test_swarm.cpp
        }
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
        for (auto n : {"idle", "death"}) {
            checkClip(n);
        }
        if (a.attack != EnemyAttack::Tentacle) { // a blow goes through that one like through jelly: SludgeRig
            checkClip("hit");
        }
        if (a.attack == EnemyAttack::WardenAxe) {
            for (auto n : {"walk", "run", "turn", "chop_windup", "chop", "chop_recover", "sweep_windup",
                           "sweep", "sweep_recover", "backhand", "backhand_recover", "kick", "kick_recover", "guard_raise",
                           "guard", "guard_walk", "guard_lower", "release", "roar", "stagger"}) {
                checkClip(n);
            }
            // The axe is where the rules say it strikes, at the moment they say so.
            const int axe = data->skeleton.find("axe");
            REQUIRE(axe >= 0);
            const float scale = enemyModelScale(a);
            const bool mirrored = std::string_view(a.model).find("twin") != std::string_view::npos;
            const nu::Vec4 head{mirrored ? -0.384f : 0.384f, 0.70f, 1.38f, 1.0f}; // of the axe, from the joint in his grip
            for (const auto blow : {AxeBlow::Chop, AxeBlow::Sweep, AxeBlow::Backhand}) {
                const char* clipName = blow == AxeBlow::Chop ? "chop" : blow == AxeBlow::Sweep ? "sweep" : "backhand";
                CAPTURE(clipName);
                const auto clip = std::find_if(data->animations.begin(), data->animations.end(), [&](const auto& c) { return c.name == clipName; });
                const AxeTiming timing = axeTiming(blow);
                CHECK(clip->duration == doctest::Approx(timing.swing).epsilon(0.02));
                nu::Pose pose;
                std::vector<nu::Mat4> globals, palette;
                float farthest = 0.0f;
                for (float t = timing.contact; t <= timing.until + 0.001f; t += 0.02f) {
                    nu::sampleClip(data->skeleton, *clip, t, false, pose);
                    nu::computeSkinPalette(data->skeleton, pose, globals, palette);
                    const nu::Vec3 at = scale * nu::Vec3{globals[static_cast<size_t>(axe)] * head};
                    farthest = std::max(farthest, at.z);
                    if (blow == AxeBlow::Chop) {
                        CHECK(at.y < 1.4f);
                        CHECK(std::abs(at.x) < a.slamRadius);
                    } else {
                        CHECK(at.y > 0.8f); // across him, not over his head
                        CHECK(at.y < 2.5f); // half the blade hangs below this
                    }
                }
                const float reach = blow == AxeBlow::Chop ? a.slamReach : a.sweepReach;
                CHECK(farthest < reach);
                CHECK(farthest > reach - 1.9f); // the blade goes on for more than a metre past the middle of its head
            }
            continue;
        }
        if (a.attack == EnemyAttack::Tentacle) { // test_walking_sludge.cpp holds their lengths against the rules
            for (auto n : {"walk", "run", "turn", "stagger", "cling_idle", "cling_walk", "cling_run", "cling_windup", "cling_strike", "cling_recover",
                           "let_go", "fall", "land", "lash_windup", "lash", "lash_recover", "sweep_windup", "sweep", "sweep_recover", "claw_windup",
                           "claw", "claw_recover"}) {
                checkClip(n);
            }
            continue;
        }
        checkClip("rise");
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
            for (auto n : {"walk", "run", "back", "sidestep", "spit_windup", "spit", "stagger", "finished"}) {
                checkClip(n);
            }
        } else if (a.attack == EnemyAttack::MeleeSlam) {
            for (auto n : {"walk", "stride", "turn", "slam_windup", "slam", "recover", "stagger", "shield_raise", "shield", "shield_walk", "shield_lower", "scavenge"}) {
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
