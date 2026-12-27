#include "swarm.hpp"

#include "enemy_clips.hpp"
#include "nu/assets/gltf_loader.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <vector>

namespace {
using namespace nine;

constexpr float kTick = 1.0f / 60.0f;
const nu::Vec3 kMiddle{0.0f, kSwarmBody, 0.0f};

struct Flock {
    struct One {
        SwarmerState s;
        nu::Vec3 feet{0.0f};
        float yaw = 0.0f;
        float struck = 0.0f;
    };
    std::vector<One> all;
    SwarmTuning tuning{};
    SwarmBody body{};
    std::mt19937 rng{5};
    nu::Vec3 prey{0.0f, 0.95f, 0.0f};
    nu::Vec3 preyVelocity{0.0f};
    int bites = 0, dives = 0, most = 0, home = 0;
    bool leave = false;
    float fastest = 0.0f, hardest = 0.0f, lowest = 10.0f;

    explicit Flock(int n) {
        for (int i = 0; i < n; ++i) {
            One& o = all.emplace_back();
            const NestHole& h = kNestHoleTable[static_cast<size_t>(i) % 12];
            startSwarmer(o.s, o.feet, o.yaw, h.at + nu::Vec3{0.0f, 0.0f, -11.0f}, h.out, 0.0f, rng);
        }
    }

    void tick() {
        prey += preyVelocity * kTick;
        std::vector<SwarmerState*> ring;
        std::vector<nu::Vec3> at;
        int divers = 0;
        for (One& o : all) {
            if (!o.s.airborne() || o.s.move == SwarmMove::Fall) {
                continue;
            }
            at.push_back(o.feet + kMiddle);
            divers += o.s.attacking() ? 1 : 0;
            if (o.s.move == SwarmMove::Fly) {
                ring.push_back(&o.s);
            }
        }
        spreadRing(ring, kTick);
        for (One& o : all) {
            SwarmSense sense;
            sense.prey = prey;
            sense.preyVelocity = preyVelocity;
            sense.crowd = crowdPush(o.feet + kMiddle, at);
            sense.leave = leave;
            sense.mayDive = divers < tuning.divers;
            const nu::Vec3 before = o.s.velocity;
            const bool attacked = o.s.attacking();
            const bool flew = o.s.move == SwarmMove::Fly;
            o.struck = std::max(0.0f, o.struck - kTick);
            const SwarmStep step = stepSwarmer(o.s, o.feet, o.yaw, o.struck > 0.0f, sense, body, tuning, rng, kTick);
            divers += o.s.attacking() && !attacked ? 1 : 0;
            most = std::max(most, divers);
            bites += step.bit ? 1 : 0;
            dives += step.dived ? 1 : 0;
            home += step.left ? 1 : 0;
            fastest = std::max(fastest, glm::length(o.s.velocity));
            if (flew && o.s.move == SwarmMove::Fly) {
                hardest = std::max(hardest, glm::length(o.s.velocity - before) / kTick);
            }
            if (o.s.move != SwarmMove::Emerge) {
                lowest = std::min(lowest, o.feet.y);
            }
            REQUIRE(std::isfinite(o.feet.x + o.feet.y + o.feet.z + o.yaw + o.s.bank + o.s.pitch));
            CHECK(std::abs(o.s.bank) < 1.6f);
            CHECK(std::abs(o.s.pitch) < 1.9f);
        }
    }
    void run(float seconds) {
        for (int i = 0; i < static_cast<int>(seconds / kTick); ++i) {
            tick();
        }
    }
};

float widestGap(const Flock& f) {
    std::vector<float> round;
    for (const auto& o : f.all) {
        round.push_back(std::atan2(o.feet.x - f.prey.x, o.feet.z - f.prey.z));
    }
    std::sort(round.begin(), round.end());
    float gap = round.front() + 6.2831853f - round.back();
    for (size_t i = 1; i < round.size(); ++i) {
        gap = std::max(gap, round[i] - round[i - 1]);
    }
    return gap;
}

TEST_CASE("A swarm closes round its prey, and its wings have limits") {
    Flock f(12);
    f.run(4.0f);
    float gaps = 0.0f;
    int close = 0, looks = 0;
    for (int i = 0; i < 20; ++i) {
        f.run(0.25f);
        gaps += widestGap(f) / 20.0f;
        for (const auto& o : f.all) {
            close += glm::distance(o.feet + kMiddle, f.prey) < 6.0f ? 1 : 0;
            ++looks;
        }
    }
    CHECK(gaps < 1.8f); // radians: no way out behind him
    CHECK(close > looks * 9 / 10);
    CHECK(f.fastest < 1.15f * f.tuning.diveSpeed);
    CHECK(f.hardest <= f.tuning.thrust * 1.05f + 60.0f * 5.5f); // at most a bounce off the floor
    CHECK(f.lowest > -0.01f);
}

TEST_CASE("They take turns, and a bite is a matter of hitting him") {
    Flock still(12);
    still.run(15.0f);
    CHECK(still.most <= still.tuning.divers);
    CHECK(still.bites > 10);
    CHECK(still.bites <= still.dives);
    MESSAGE("he stands still for 15 s: ", still.bites, " bites in ", still.dives, " dives");

    // Running straight on, he is still caught; sidestepping as they come, much less.
    Flock dodged(12);
    dodged.run(3.0f);
    dodged.bites = dodged.dives = 0;
    float side = 1.0f;
    for (int i = 0; i < 15 * 60; ++i) {
        const bool coming = std::any_of(dodged.all.begin(), dodged.all.end(), [](const auto& o) { return o.s.move == SwarmMove::Dive && o.s.time < kTick * 1.5f; });
        side = coming ? -side : side;
        dodged.preyVelocity = {7.0f * side, 0.0f, 0.0f};
        dodged.tick();
    }
    CHECK(dodged.dives > 5);
    MESSAGE("he turns as each one dives: ", dodged.bites, " bites in ", dodged.dives, " dives");
    CHECK(static_cast<float>(dodged.bites) / static_cast<float>(dodged.dives) < 0.75f * static_cast<float>(still.bites) / static_cast<float>(still.dives));
}

TEST_CASE("When the nest sleeps they fly home, each into its own hole") {
    Flock f(12);
    f.run(4.0f);
    f.leave = true;
    f.prey = {0.0f, 0.95f, 40.0f};
    f.run(8.0f);
    CHECK(f.home == 12);
    for (const auto& o : f.all) {
        CHECK(o.s.move == SwarmMove::Gone);
        CHECK(glm::distance(o.feet + kMiddle, o.s.mouth) < 0.6f);
    }
}

TEST_CASE("A blow throws a swarmer, a dead one falls and lies there") {
    Flock f(1);
    f.run(4.0f);
    auto& o = f.all[0];
    o.struck = 0.5f;
    o.s.velocity = {6.0f, 0.0f, 0.0f};
    const nu::Vec3 from = o.feet;
    f.run(0.4f);
    CHECK(o.feet.x > from.x + 0.8f);
    CHECK_FALSE(o.s.attacking());

    o.struck = 0.0f;
    f.run(1.0f);
    killSwarmer(o.s, f.rng);
    CHECK(o.s.move == SwarmMove::Fall);
    f.run(2.0f);
    CHECK(o.s.move == SwarmMove::Lie);
    CHECK(o.feet.y == doctest::Approx(0.0f));
    CHECK(glm::length(o.s.velocity) < 0.1f);
}

TEST_CASE("The nest sleeps until he comes, pours out a swarm, and never stops until it is dead") {
    SwarmTuning t;
    std::mt19937 rng{3};
    NestState n;
    NestSense s;
    int out = 0;
    const auto run = [&](float seconds) {
        int sent = 0;
        for (int i = 0; i < static_cast<int>(seconds * 60.0f); ++i) {
            s.out = out;
            const NestStep step = stepNest(n, s, t, rng, kTick);
            sent += step.sends ? 1 : 0;
            out += step.sends ? 1 : 0;
        }
        return sent;
    };
    CHECK(run(10.0f) == 0);
    s.distance = 8.0f;
    CHECK(run(3.4f) == t.burst);
    CHECK(n.mood == NestMood::Awake);
    out = 6; // he has shot half of them
    const int more = run(20.0f);
    CHECK(more >= 6);
    CHECK(out <= t.alive + t.follow);
    CHECK(run(20.0f) <= t.follow); // full
    out = 0;
    CHECK(run(30.0f) >= 8);

    SUBCASE("He leaves: it sleeps, and wakes again") {
        s.distance = t.leash + 5.0f;
        run(t.forget + 0.2f);
        CHECK(n.mood == NestMood::Asleep);
        CHECK(run(10.0f) == 0);
        s.distance = 5.0f;
        out = 0;
        CHECK(run(3.4f) == t.burst);
    }
    SUBCASE("Dead: a last few crawl out, and that is all") {
        s.alive = false;
        out = 0;
        CHECK(run(1.5f) == 0);
        const int last = run(6.0f);
        CHECK(last >= t.last - 1);
        CHECK(last <= t.last);
        CHECK(run(30.0f) == 0);
    }
    SUBCASE("Shot from afar it wakes too") {
        n = {};
        s.distance = 60.0f;
        s.hurt = true;
        CHECK(run(3.0f) > 0);
    }
}

TEST_CASE("Only the first burst pays") {
    SwarmTuning t;
    std::mt19937 rng{3};
    NestState n;
    NestSense s;
    s.distance = 5.0f;
    int paid = 0;
    for (int i = 0; i < 60 * 60; ++i) {
        paid += stepNest(n, s, t, rng, kTick).pays ? 1 : 0;
    }
    CHECK(paid == t.burst);
}

TEST_CASE("Holes: wide enough, one at a time, rather those on his side") {
    std::mt19937 rng{9};
    NestState n;
    int front = 0;
    for (int i = 0; i < 400; ++i) {
        const int k = pickHole(n, {0.0f, 0.0f, 8.0f}, rng);
        REQUIRE(k >= 0);
        CHECK(kNestHoleTable[static_cast<size_t>(k)].wide >= 0.14f);
        front += kNestHoleTable[static_cast<size_t>(k)].out.z > 0.0f ? 1 : 0;
    }
    CHECK(front > 250);
    CHECK(front < 400);
    n.gape.fill(0.1f);
    CHECK(pickHole(n, {0.0f, 0.0f, 8.0f}, rng) == -1);
    CHECK(holeGape(-1.0f) == 1.0f);
    CHECK(holeGape(kSwarmAirborne - 0.001f) > 1.25f);
    CHECK(holeGape(1.3f) == doctest::Approx(1.0f).epsilon(0.01));
}

TEST_CASE("Swarmer and nest: the models have the clips, and the clips the times, that the rules count on") {
    const auto types = defaultEnemyArchetypes();
    const std::pair<const char*, float> swarmer[] = {{"idle", 0.0f}, {"crawl", 0.0f}, {"fly", 0.0f}, {"dash", 0.0f}, {"dive", 0.0f},
                                                     {"emerge", kSwarmEmerge}, {"rear", 0.0f}, {"bite", kSwarmBite}, {"hit", 0.0f},
                                                     {"death", kSwarmDrop}, {"land", kSwarmLand}};
    const std::pair<const char*, float> nest[] = {{"idle", 0.0f}, {"wake", kNestWake}, {"awake", 0.0f}, {"hit", kNestShudder}, {"death", kNestDeath}};
    const auto check = [&](EnemyType type, std::span<const std::pair<const char*, float>> clips) {
        const auto data = nu::loadGltf(std::filesystem::path(NU_TEST_SOURCE_DIR) / "assets" / types[static_cast<size_t>(type)].model);
        REQUIRE(data);
        for (const auto& [name, seconds] : clips) {
            CAPTURE(name);
            const std::string_view want = name;
            const auto it = std::find_if(data->animations.begin(), data->animations.end(), [&](const auto& c) { return c.name == want; });
            REQUIRE(it != data->animations.end());
            if (seconds > 0.0f) {
                CHECK(it->duration == doctest::Approx(seconds).epsilon(0.02));
            }
        }
        return data->skeleton;
    };
    check(EnemyType::Swarmer, swarmer);
    const auto skeleton = check(EnemyType::Nest, nest);
    std::vector<nu::Mat4> globals, palette;
    nu::Pose rest;
    for (const auto& joint : skeleton.joints) {
        rest.push_back(joint.rest);
    }
    nu::computeSkinPalette(skeleton, rest, globals, palette);
    for (size_t k = 0; k < kNestHoles; ++k) { // the table was written with this model
        const int j = skeleton.find("hole_" + std::to_string(k));
        REQUIRE(j >= 0);
        CHECK(glm::distance(nu::Vec3{globals[static_cast<size_t>(j)][3]}, kNestHoleTable[k].at) < 0.002f);
        CHECK(glm::length(kNestHoleTable[k].out) == doctest::Approx(1.0f).epsilon(0.01));
    }
}

TEST_CASE("Every state of a swarmer and a nest has its clip") {
    const auto types = defaultEnemyArchetypes();
    Enemy e;
    e.type = EnemyType::Swarmer;
    const auto& a = types[static_cast<size_t>(EnemyType::Swarmer)];
    const auto name = [&] { return enemyClipPhase(e, a, 0.0f, false, 0.55f).name; };
    CHECK(name() == "fly");
    e.swarm.darting = true;
    CHECK(name() == "dash");
    e.staggerTimer = 0.2f;
    e.staggerDuration = 0.5f;
    CHECK(name() == "hit");
    e.staggerTimer = 0.0f;
    e.swarm.move = SwarmMove::Rear;
    e.swarm.time = a.windupDuration * 0.5f;
    CHECK(name() == "rear");
    CHECK(enemyClipPhase(e, a, 0.0f, false, 0.55f).phase == doctest::Approx(0.5f));
    e.swarm.move = SwarmMove::Bite;
    CHECK(name() == "bite");
    e.alive = false;
    e.swarm.move = SwarmMove::Fall;
    CHECK(name() == "death");
    e.swarm.move = SwarmMove::Lie;
    CHECK(name() == "land");

    Enemy n;
    n.type = EnemyType::Nest;
    const auto nestName = [&] { return enemyClipPhase(n, types[static_cast<size_t>(EnemyType::Nest)], 0.0f, false, 4.0f).name; };
    CHECK(nestName() == "idle");
    n.nest.mood = NestMood::Awake;
    CHECK(nestName() == "awake");
    shakeNest(n.nest);
    CHECK(nestName() == "hit");
    n.alive = false;
    CHECK(nestName() == "death");
}
} // namespace
