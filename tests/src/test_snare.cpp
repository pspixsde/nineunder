#include "encounter.hpp"
#include "enemy_clips.hpp"
#include "game_math.hpp"
#include "player_body.hpp"
#include "snare.hpp"

#include "nu/assets/gltf_loader.hpp"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>

namespace {
using namespace nine;

const EnemyArchetype& warden() {
    static const EnemyArchetypes all = defaultEnemyArchetypes();
    return all[static_cast<size_t>(EnemyType::Warden)];
}

/// Throws one from `dist` metres at someone who runs at `before` until the throw and at `after(t)` from then on, in ticks
/// like updateSnares(). Does it catch him?
bool caught(float dist, const nu::Vec3& before, const std::function<nu::Vec3(float)>& after) {
    const auto& arch = warden();
    nu::Vec3 him{0.0f, kPlayerFootOffset, dist};
    nu::Vec3 at{0.0f, 3.6f, 0.9f};
    nu::Vec3 v = throwSnare(at, him + nu::Vec3{0.0f, 0.25f, 0.0f}, before, kPlayerRunSpeed, {0.0f, 0.0f, 1.0f}, arch.snareSpeed);
    constexpr float dt = 1.0f / 60.0f;
    for (float t = 0.0f; at.y > 0.0f && t < 3.0f; t += dt) {
        him += after(t) * dt;
        const nu::Vec3 from = at;
        v.y -= kSnareGravity * dt;
        at += v * dt;
        const nu::Vec3 step = at - from;
        const float len = glm::length(step);
        const nu::Vec3 feet = him - nu::Vec3{0.0f, kPlayerFootOffset + 0.5f * arch.snareRadius, 0.0f};
        const auto hit = rayHitsCapsule(from, step / len, feet, kPlayerCapsuleRadius + arch.snareRadius, kPlayerFootOffset + 0.5f * arch.snareRadius);
        if (hit && *hit <= len) {
            return true;
        }
    }
    return false;
}

TEST_CASE("A snare catches who stands or runs straight on, and misses who changes his mind once it flies") {
    const nu::Vec3 still{0.0f};
    const nu::Vec3 right{-kPlayerRunSpeed, 0.0f, 0.0f};
    for (const float dist : {warden().snareNear, 15.0f, warden().snareFar - 2.0f}) {
        CAPTURE(dist);
        CHECK(caught(dist, still, [&](float) { return still; }));
        CHECK(caught(dist, right, [&](float) { return right; }));
        CHECK(caught(dist, -right, [&](float) { return -right; }));
        // A quarter of a second to see it leave his hand.
        CHECK_FALSE(caught(dist, right, [&](float t) { return t < 0.25f ? right : -right; }));
        CHECK_FALSE(caught(dist, right, [&](float t) { return t < 0.15f ? right : still; }));
        CHECK_FALSE(caught(dist, still, [&](float t) { return t < 0.22f ? still : right; }));
    }
}

TEST_CASE("He throws a snare no farther round than his arm goes, and never past a dash's speed") {
    const nu::Vec3 front{0.0f, 0.0f, 1.0f};
    const nu::Vec3 v = throwSnare({0.0f, 3.0f, 0.0f}, {-20.0f, 1.0f, 0.0f}, nu::Vec3{0.0f}, 7.0f, front, 21.0f);
    CHECK(std::atan2(v.x, v.z) == doctest::Approx(-kSnareTurn));
    CHECK(glm::length(nu::Vec2{v.x, v.z}) == doctest::Approx(21.0f));
    const nu::Vec3 run = throwSnare({0.0f, 3.0f, 0.0f}, {0.0f, 1.0f, 15.0f}, {7.0f, 0.0f, 0.0f}, 7.0f, front, 21.0f);
    const nu::Vec3 dash = throwSnare({0.0f, 3.0f, 0.0f}, {0.0f, 1.0f, 15.0f}, {30.0f, 0.0f, 0.0f}, 7.0f, front, 21.0f);
    CHECK(glm::length(run - dash) < 1.0e-3f);
}

TEST_CASE("Nothing of theirs lands on him while he is bound, or right after") {
    Enemy enemy;
    enemy.type = EnemyType::Warden;
    Bonds bonds;
    CHECK(snaredFor(bonds, false) == 0.0f);
    CHECK(mayStrikeSnared(0.1f, 0.0f, -1.0f));
    for (float t = 0.0f; t < kBoundFree; t += 0.05f) {
        bonds.time = t;
        const float held = snaredFor(bonds, false);
        for (const bool enraged : {false, true}) {
            enemy.warden.enraged = enraged;
            for (const AxeBlow blow : {AxeBlow::Chop, AxeBlow::Sweep, AxeBlow::Backhand}) {
                const float land = secondsToLand(enemy, blow, warden());
                if (mayStrikeSnared(land, held, -1.0f)) {
                    CHECK(t + land >= kBoundFree + kSnareGrace - 1.0e-4f);
                }
            }
        }
    }
    CHECK(snaredFor(Bonds{}, true) == kBoundFree); // it may yet catch him
    CHECK_FALSE(mayStrikeSnared(1.4f, 0.0f, 0.8f)); // his brother's snare would come first
    CHECK(mayStrikeSnared(0.6f, 0.0f, 0.8f));
}

TEST_CASE("The beats of the snare follow each other, and an end to the throw ends it") {
    CHECK(kSnarePlant < kSnareDraw);
    CHECK(kSnareDraw < kSnareWhirl);
    CHECK(kSnareLoose - kSnareWhirl > 0.6f); // long enough over his head to be seen from across the arena
    CHECK(kSnareLoose < kSnareTake);
    CHECK(kSnareTake < kSnareSeconds);
    CHECK(kBoundWrapped < kBoundStrains[0]);
    CHECK(kBoundStrains[1] < kBoundBurst);
    CHECK(kBoundBurst < kBoundFree);
    CHECK(snareTurns(kSnareDraw) == 0.0f);
    CHECK(snareTurns(kSnareLoose) > 2.0f);

    Enemy enemy;
    enemy.type = EnemyType::Warden;
    CHECK(snareLooseIn(enemy.warden) < 0.0f);
    enemy.warden.snareTime = 0.5f;
    CHECK(snareLooseIn(enemy.warden) == doctest::Approx(kSnareLoose - 0.5f));
    CHECK(enemyClipPhase(enemy, warden(), 0.0f, false, 1.0f).name == "snare");
    enrageSurvivor(enemy);
    CHECK(enemy.warden.snareTime < 0.0f);
}

const std::filesystem::path kModels = std::filesystem::path(NU_TEST_SOURCE_DIR) / "assets/models/character";

/// Every joint `seconds` into a clip of a file, in the model's own space.
struct Played {
    explicit Played(const char* file, std::string_view name) : data(nu::loadGltf(kModels / file)) {
        REQUIRE(data);
        const auto it = std::find_if(data->animations.begin(), data->animations.end(), [&](const auto& c) { return c.name == name; });
        REQUIRE(it != data->animations.end());
        clip = &*it;
    }
    void at(float seconds) {
        nu::Pose pose;
        nu::sampleClip(data->skeleton, *clip, seconds, false, pose);
        nu::computeSkinPalette(data->skeleton, pose, globals, palette);
    }
    [[nodiscard]] nu::Mat4 joint(const char* name) const {
        const int i = data->skeleton.find(name);
        REQUIRE(i >= 0);
        return globals[static_cast<size_t>(i)];
    }
    decltype(nu::loadGltf(std::filesystem::path{})) data;
    const nu::AnimationClip* clip = nullptr;
    std::vector<nu::Mat4> globals, palette;
};

TEST_CASE("Both Wardens leave the axe in the stone and find it where they left it") {
    for (const bool twin : {false, true}) {
        CAPTURE(twin);
        Played throwing(twin ? "chr_warden_twin_moves.glb" : "chr_warden_moves.glb", "snare");
        const char* hand = twin ? "hand_l" : "hand_r";
        const float side = twin ? -1.0f : 1.0f;
        CHECK(throwing.clip->duration == doctest::Approx(kSnareSeconds).epsilon(0.01));
        const auto edge = [&] { // the lower end of its edge, the corners of enemy_animator.cpp
            const nu::Mat4 axe = throwing.joint("axe");
            return std::min((axe * nu::Vec4{0.46f * side, 0.84f, 0.92f, 1.0f}).y, (axe * nu::Vec4{0.44f * side, 0.80f, 2.22f, 1.0f}).y);
        };
        throwing.at(0.5f * kSnarePlant);
        CHECK(edge() > 0.5f);
        throwing.at(kSnarePlant);
        CHECK(edge() < 0.08f); // the horns of the crescent reach lower than its edge
        CHECK(edge() > -0.25f);
        const nu::Vec3 left{throwing.joint(hand)[3]};
        throwing.at(kSnareTake);
        CHECK(glm::distance(left, nu::Vec3{throwing.joint(hand)[3]}) < 0.04f);
        throwing.at(kSnareLoose);
        const nu::Vec3 loose{throwing.joint(hand)[3]};
        CHECK(loose.y > 2.0f); // over his head, going forward
        throwing.at(kSnareLoose - 0.08f);
        CHECK(loose.z - throwing.joint(hand)[3].z > 0.2f);
    }
}

TEST_CASE("The chains stay on Scoriath while he fights them, and he is out of them when they break") {
    Played bound("chr_scoriath_moves.glb", "snared");
    CHECK(bound.clip->duration > kBoundFree);
    const auto fists = [&](float t) {
        bound.at(t);
        return glm::distance(nu::Vec3{bound.joint("hand_l")[3]}, nu::Vec3{bound.joint("hand_r")[3]});
    };
    for (float t = kBoundWrapped; t < kBoundBurst - 0.03f; t += 0.05f) {
        CAPTURE(t);
        CHECK(fists(t) < 0.8f);
    }
    CHECK(fists(kBoundBurst + 0.09f) > 1.4f);

    std::ifstream file(kModels / "chr_scoriath_bonds.json");
    REQUIRE(file);
    const auto strands = nlohmann::json::parse(file).at("strands");
    CHECK(strands.size() == static_cast<size_t>(kSnareArms));
    for (float t = kBoundWrapped; t < kBoundBurst; t += 0.1f) {
        CAPTURE(t);
        bound.at(t);
        for (const auto& strand : strands) {
            CHECK(strand.size() > 20);
            float length = 0.0f;
            nu::Vec3 last{0.0f};
            for (size_t k = 0; k < strand.size(); ++k) {
                const auto& row = strand[k];
                REQUIRE(row.size() == 14);
                nu::Vec3 p{0.0f};
                float whole = 0.0f;
                for (size_t j = 0; j < 4; ++j) {
                    const auto joint = row[6 + j].get<size_t>();
                    const float weight = row[10 + j];
                    REQUIRE(joint < bound.palette.size());
                    p += weight * nu::Vec3{bound.palette[joint] * nu::Vec4{row[0].get<float>(), row[1].get<float>(), row[2].get<float>(), 1.0f}};
                    whole += weight;
                }
                CHECK(whole == doctest::Approx(1.0f).epsilon(0.002));
                CHECK(p.y > 0.2f);
                CHECK(p.y < 2.9f);
                CHECK(std::hypot(p.x, p.z) < 1.4f);
                length += k > 0 ? glm::distance(p, last) : 0.0f;
                last = p;
            }
            // The game shares the strain among the links: more than this and they come apart, or run into each other.
            const float pitch = length / static_cast<float>(strand.size() - 1);
            CHECK(pitch > 0.86f * kSnareLink);
            CHECK(pitch < 1.12f * kSnareLink);
        }
    }
}
} // namespace
