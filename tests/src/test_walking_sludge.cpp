#include "enemy_clips.hpp"
#include "walking_sludge.hpp"

#include "nu/assets/gltf_loader.hpp"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {
using namespace nine;

constexpr float kDt = 1.0f / 60.0f;
constexpr float kHalf = 0.95f;
constexpr nu::Vec3 kUp{0.0f, 1.0f, 0.0f};

const EnemyArchetype& sludge() {
    static const EnemyArchetypes all = defaultEnemyArchetypes();
    return all[static_cast<size_t>(EnemyType::Sludge)];
}

struct Box {
    nu::Vec3 low, high;
};

/// A world of boxes, met from outside only, as the physics' rays do.
SurfaceCast worldOf(std::vector<Box> boxes) {
    return [boxes = std::move(boxes)](const nu::Vec3& from, const nu::Vec3& dir, float reach) {
        std::optional<SurfaceHit> best;
        for (const Box& b : boxes) {
            float enter = -1.0e9f, leave = 1.0e9f;
            nu::Vec3 normal{0.0f};
            bool misses = false;
            for (int k = 0; k < 3; ++k) {
                if (std::abs(dir[k]) < 1.0e-7f) {
                    misses = misses || from[k] < b.low[k] || from[k] > b.high[k];
                    continue;
                }
                const float a = (b.low[k] - from[k]) / dir[k], c = (b.high[k] - from[k]) / dir[k];
                if (std::min(a, c) > enter) {
                    enter = std::min(a, c);
                    normal = nu::Vec3{0.0f};
                    normal[k] = dir[k] > 0.0f ? -1.0f : 1.0f;
                }
                leave = std::min(leave, std::max(a, c));
            }
            if (!misses && enter >= 0.0f && enter <= leave && enter <= reach && (!best || enter < best->distance)) {
                best = SurfaceHit{from + dir * enter, normal, enter};
            }
        }
        return best;
    };
}

const Box kFloor{{-30, -1, -30}, {30, 0, 30}};
const Box kCeiling{{-12, 8, -12}, {12, 9, 12}};

float gapTo(const std::vector<Box>& boxes, const nu::Vec3& p) {
    float least = 1.0e9f;
    for (const Box& b : boxes) {
        least = std::min(least, glm::length(glm::max(glm::max(b.low - p, p - b.high), nu::Vec3{0.0f})));
    }
    return least;
}

struct Way {
    float left = 0.0f;     ///< Metres to the goal at the end.
    float seconds = 0.0f;  ///< Until it was within a metre of it.
    float jerk = 0.0f;     ///< Most degrees its back turned in one tick.
    float gap = 0.0f;      ///< Most metres it came off what it holds on to, and...
    float deep = 0.0f;     ///< ...got into it.
    float leap = 0.0f;     ///< Most metres it went in one tick.
};

Way go(SludgeState& s, const nu::Vec3& goal, float speed, const std::vector<Box>& boxes, float seconds = 8.0f) {
    const SurfaceCast cast = worldOf(boxes);
    Way w;
    w.seconds = seconds;
    for (float t = 0.0f; t < seconds; t += kDt) {
        const nu::Vec3 was = s.centre, up = s.up;
        crawl(s, goal, speed, glm::radians(170.0f), kHalf, 3.0f, kDt, cast);
        w.leap = std::max(w.leap, glm::distance(was, s.centre));
        w.jerk = std::max(w.jerk, glm::degrees(std::acos(std::clamp(glm::dot(up, s.up), -1.0f, 1.0f))));
        const float gap = gapTo(boxes, s.centre);
        w.gap = std::max(w.gap, gap - kHalf);
        w.deep = std::max(w.deep, kHalf - gap);
        if (glm::distance(s.centre, goal) < 1.0f) {
            w.seconds = t;
            break;
        }
    }
    w.left = glm::distance(s.centre, goal);
    return w;
}

} // namespace

TEST_CASE("Walking sludge: it hangs itself from what there is") {
    SludgeState s;
    REQUIRE(findPerch(s, {0, 0, 0}, kHalf, worldOf({kFloor, kCeiling})));
    CHECK(s.move == SludgeMove::Perch);
    CHECK(s.up.y == doctest::Approx(-1.0f));
    CHECK(s.centre.y == doctest::Approx(8.0f - kHalf).epsilon(0.01));
    CHECK(sludgeFeet(s, kHalf).y == doctest::Approx(8.0f - 2.0f * kHalf).epsilon(0.01)); // what shots hit is where it hangs

    SludgeState wall;
    REQUIRE(findPerch(wall, {0, 0, 0}, kHalf, worldOf({kFloor, {{4, 0, -9}, {5, 9, 9}}})));
    CHECK(wall.up.x == doctest::Approx(-1.0f));
    CHECK(wall.centre.x == doctest::Approx(4.0f - kHalf).epsilon(0.01));
    CHECK(wall.centre.y > 3.0f);

    SludgeState none;
    CHECK_FALSE(findPerch(none, {0, 0, 0}, kHalf, worldOf({kFloor})));                                    // the open
    CHECK_FALSE(findPerch(none, {0, 0, 0}, kHalf, worldOf({kFloor, {{-9, 2.4f, -9}, {9, 3, 9}}})));      // a roof too low
    CHECK_FALSE(findPerch(none, {0, 0, 0}, kHalf, worldOf({kFloor, {{-9, 30, -9}, {9, 31, 9}}})));       // one out of its reach
    CHECK(none.move == SludgeMove::Ground);
}

TEST_CASE("Walking sludge: it crawls over ceilings, corners and beams without letting go") {
    const float speed = sludge().fleeSpeed;
    const auto start = [](const std::vector<Box>& boxes, const nu::Vec3& at) {
        SludgeState s;
        REQUIRE(findPerch(s, at, kHalf, worldOf(boxes)));
        return s;
    };
    const auto steady = [&](const char* where, const Way& w) {
        INFO(where << ": left " << w.left << " m, " << w.seconds << " s, back " << w.jerk << " deg/tick, off " << w.gap << " m, in " << w.deep << " m, step " << w.leap);
        CHECK(w.left < 1.05f);
        CHECK(w.jerk < 9.0f);
        CHECK(w.gap < 0.45f);
        CHECK(w.deep < 0.55f);
        CHECK(w.leap < 0.2f);
    };
    SUBCASE("a flat ceiling, turning round first") {
        const std::vector<Box> world{kFloor, kCeiling};
        SludgeState s = start(world, {0, 0, 5});
        s.ahead = {0, 0, 1};
        const Way w = go(s, {0, 7.05f, -7}, speed, world);
        steady("ceiling", w);
        CHECK(w.seconds < 12.0f / speed + 1.8f);
        CHECK(w.gap < 0.05f);
    }
    SUBCASE("from a wall onto the ceiling") {
        const std::vector<Box> world{kFloor, kCeiling, {{6, 0, -12}, {7, 8, 12}}};
        SludgeState s;
        s.move = SludgeMove::Perch;
        s.up = {-1, 0, 0};
        s.ahead = {0, 1, 0};
        s.centre = {6 - kHalf, 4, 0};
        steady("wall to ceiling", go(s, {-3, 7.05f, 0}, speed, world));
        CHECK(s.up.y < -0.97f);
    }
    SUBCASE("under a beam") {
        const std::vector<Box> world{kFloor, kCeiling, {{2, 7.2f, -12}, {3.2f, 8, 12}}};
        SludgeState s = start(world, {-2, 0, 0});
        steady("beam", go(s, {7, 7.05f, 0}, speed, world));
    }
    SUBCASE("round a pillar") {
        const std::vector<Box> world{kFloor, kCeiling, {{2, 0, -0.7f}, {3.4f, 8, 0.7f}}};
        SludgeState s = start(world, {-2, 0, 0.3f});
        steady("pillar", go(s, {7, 7.05f, 0}, speed, world, 10.0f));
    }
    SUBCASE("the ceiling ends: it stays on it, or goes round its edge") {
        const std::vector<Box> world{kFloor, kCeiling};
        SludgeState s = start(world, {9, 0, 0});
        s.ahead = {1, 0, 0};
        const Way w = go(s, {25, 5, 0}, speed, world, 4.0f);
        CHECK(feelAround(s.centre, worldOf(world)).has_value());
        CHECK(w.gap < 0.6f);
        CHECK(s.centre.x < 12.0f + 2.0f * kHalf);
    }
    SUBCASE("down a wall only so far") {
        const std::vector<Box> world{kFloor, {{6, 0, -12}, {7, 12, 12}}};
        SludgeState s;
        s.up = {-1, 0, 0};
        s.ahead = {0, -1, 0};
        s.centre = {6 - kHalf, 7, 0};
        go(s, {0, 0, 0}, speed, world, 4.0f);
        CHECK(s.centre.y > 2.7f);
        CHECK(s.centre.y < 3.6f);
    }
}

TEST_CASE("Walking sludge: its strike outranges an Imp and still can be sidestepped") {
    const EnemyArchetypes all = defaultEnemyArchetypes();
    const EnemyArchetype& a = sludge();
    CHECK(a.attackRange > all[static_cast<size_t>(EnemyType::Imp)].attackRange);
    CHECK(a.strikeReach > a.attackRange);
    CHECK(strikeOut(0.0f, false) == doctest::Approx(0.0f));
    CHECK(strikeOut(sludgeTiming(SludgeBlow::Strike).swing, false) == doctest::Approx(1.0f));
    CHECK(strikeOut(0.0f, true) == doctest::Approx(1.0f));
    CHECK(strikeOut(sludgeTiming(SludgeBlow::Strike).recover, true) == doctest::Approx(0.0f));

    const nu::Vec3 shoulder{0, 7, 0}, feet{0, 0, 9};
    const nu::Vec3 chest = feet + kUp * 1.1f;
    const nu::Vec3 tip = chest + glm::normalize(chest - shoulder);
    CHECK_FALSE(strikeTouches(shoulder, tip, 0.5f, feet, 1.8f, a.strikeRadius)); // not there yet
    CHECK(strikeTouches(shoulder, tip, 1.0f, feet, 1.8f, a.strikeRadius));
    // It makes up its mind with 32 % of the wind-up to go: at a run he is out of the way when it comes.
    const float time = 0.32f * a.windupDuration + sludgeTiming(SludgeBlow::Strike).swing;
    CHECK_FALSE(strikeTouches(shoulder, tip, 1.0f, feet + nu::Vec3{7.0f * time, 0, 0}, 1.8f, a.strikeRadius));
}

TEST_CASE("Walking sludge: a sweep takes all in front of it once, nothing behind it") {
    const float reach = sludge().sweepReach;
    const auto hits = [&](float degrees, float dist) {
        const float r = glm::radians(degrees);
        int count = 0;
        for (int i = 0; i < 18; ++i) {
            count += sweepTouches({1, 0, 2}, {0, 0, 1}, reach, static_cast<float>(i) / 18.0f, static_cast<float>(i + 1) / 18.0f, nu::Vec3{1, 0, 2} + nu::Vec3{std::sin(r), 0, std::cos(r)} * dist);
        }
        return count;
    };
    for (const float d : {-100.0f, -45.0f, 1.0f, 60.0f, 100.0f}) {
        CHECK(hits(d, 2.5f) >= 1);
        CHECK(hits(d, reach + 0.2f) == 0);
    }
    CHECK(hits(180.0f, 2.0f) == 0);
}

TEST_CASE("Walking sludge: what falls comes down where it aimed, right side up") {
    const nu::Vec3 from{2, 7, -3}, to{5, kHalf, 2};
    const SludgeDrop drop = sludgeDrop(from, to, sludge().dropPush);
    SludgeState s;
    s.centre = from;
    s.up = -kUp;
    s.ahead = {0, 0, 1};
    s.turnFrom = sludgeTurn(s.up, s.ahead);
    s.airTime = drop.time;
    nu::Vec3 v = drop.velocity;
    float most = 0.0f;
    for (float t = 0.0f; t < drop.time; t += kDt) {
        const nu::Vec3 was = s.up;
        v.y -= kSludgeGravity * kDt;
        s.centre += v * kDt;
        s.time = t + kDt;
        turnInFall(s, {1, 0, 1});
        most = std::max(most, glm::degrees(std::acos(std::clamp(glm::dot(was, s.up), -1.0f, 1.0f))));
    }
    CHECK(glm::distance(s.centre, to) < 0.35f);
    CHECK(s.up.y == doctest::Approx(1.0f));
    CHECK(glm::dot(s.ahead, glm::normalize(nu::Vec3{1, 0, 1})) == doctest::Approx(1.0f));
    CHECK(most < 14.0f);
    // The warning and the fall together leave him time to dash out from under it.
    CHECK(kSludgeLetGo + drop.time > 0.9f);
}

TEST_CASE("Walking sludge: off a wall it leaps at him, off a ceiling it never flies up into it") {
    const float push = sludge().dropPush;
    const nu::Vec3 to{11, kHalf, 0};
    const SludgeDrop wall = sludgeLeap({0, 5, 0}, to, {1, 0, 0}, push, 12.0f);
    CHECK(wall.velocity.y > 1.0f);
    CHECK(wall.velocity.x * wall.time == doctest::Approx(11.0f));
    CHECK(5.0f + wall.velocity.y * wall.time - 0.5f * kSludgeGravity * wall.time * wall.time == doctest::Approx(kHalf));
    CHECK(wall.time < 1.2f);

    const SludgeDrop ceiling = sludgeLeap({0, 5, 0}, to, {0, -1, 0}, push, 12.0f);
    CHECK(ceiling.velocity.y <= 0.0f);
    CHECK(ceiling.velocity.x == doctest::Approx(12.0f)); // too far: it comes down short of him
    CHECK(ceiling.velocity.x * ceiling.time < 11.0f);

    const SludgeDrop under = sludgeLeap({0, 7, 0}, {1, kHalf, 0}, {0, -1, 0}, push, 12.0f);
    CHECK(under.velocity.y == doctest::Approx(-push));
}

TEST_CASE("Walking sludge: its pads find the ground they stand on") {
    const auto cast = worldOf({kFloor, {{0.3f, 0, 0.2f}, {3, 0.3f, 3}}}); // a step under its left fore pad
    SludgeState s;
    s.centre = {0, kHalf, 0};
    for (int i = 0; i < 60; ++i) {
        placePads(s, kHalf, kDt, cast);
    }
    CHECK(s.pads[0] == doctest::Approx(0.3f).epsilon(0.02));
    CHECK(s.pads[1] == doctest::Approx(0.0f));
    CHECK(s.pads[2] == doctest::Approx(0.0f));
}

TEST_CASE("Walking sludge: the game keeps time with its clips") {
    const std::filesystem::path root{NU_TEST_SOURCE_DIR};
    std::ifstream file(root / "assets/source/character/chr_sludge/clips.json");
    const auto clips = nlohmann::json::parse(file).at("clips");
    const auto is = [&](const char* clip, float seconds) {
        INFO(clip);
        CHECK(clips.at(clip).get<float>() == doctest::Approx(seconds).epsilon(0.01));
    };
    const EnemyArchetype& a = sludge();
    constexpr std::array kNames{"cling_", "lash", "sweep", "claw"};
    for (size_t i = 0; i < kNames.size(); ++i) {
        const auto blow = static_cast<SludgeBlow>(i);
        const std::string n = kNames[i];
        is((i == 0 ? n + "windup" : n + "_windup").c_str(), sludgeWindup(a, blow));
        is((i == 0 ? n + "strike" : n).c_str(), sludgeTiming(blow).swing);
        is((i == 0 ? n + "recover" : n + "_recover").c_str(), sludgeTiming(blow).recover);
    }
    is("let_go", kSludgeLetGo);
    is("land", kSludgeLand);

    // Whatever it does there is a clip for it.
    std::vector<Enemy> all(1);
    Enemy& e = all[0];
    e.type = EnemyType::Sludge;
    const auto has = [&] {
        const auto c = enemyClipPhase(e, a, 0.0f, false, 1.783f);
        INFO(c.name);
        CHECK(clips.contains(std::string{c.name}));
        CHECK(c.phase >= 0.0f);
        CHECK(c.phase <= 1.0f);
    };
    for (const auto move : {SludgeMove::Ground, SludgeMove::Perch, SludgeMove::LetGo, SludgeMove::Fall, SludgeMove::Land}) {
        e.sludge.move = move;
        for (const float pace : {0.0f, 1.0f, 4.0f}) {
            e.sludge.pace = pace;
            has();
        }
        for (const auto ai : {EnemyAiState::Lunge, EnemyAiState::Recover}) {
            for (int blow = 0; blow < 4; ++blow) {
                e.ai = ai;
                e.sludge.blow = static_cast<SludgeBlow>(blow);
                has();
            }
        }
        e.ai = EnemyAiState::Chase;
        e.alive = false;
        has();
        e.alive = true;
    }
}
