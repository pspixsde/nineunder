#include "bridge_chain.hpp"
#include "cutscene.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <cmath>

using namespace nine;

namespace {

constexpr float kStep = 1.0f / 60.0f;

/// The two chains as Arena I hangs them (assets/maps/arena_i.json).
struct Rig {
    nu::Vec3 shackle{};
    nu::Vec3 foot{};
    float side = 1.0f;
    nu::Vec3 ring(float down) const { // the leaf's hinge is at (0, 4, 115.6); it falls toward -z
        const float a = 1.52f * (1.0f - down);
        const nu::Vec2 at{0.62f, 11.0f}; // over the deck, out along it
        return {side * 3.4f, 4.0f + at.x * std::cos(a) + at.y * std::sin(a), 115.6f - (at.y * std::cos(a) - at.x * std::sin(a))};
    }
};
const Rig kWest{{-43.6f, 8.27f, 81.0f}, {-6.4f, 4.0f, 117.6f}, -1.0f};
const Rig kEast{{63.4f, 9.3f, 109.6f}, {6.4f, 4.0f, 117.6f}, 1.0f};

/// Rolling ground, 4 m up in the middle: it slopes and has steps, as the crags do.
ChainFloor rollingFloor() {
    ChainFloor f;
    f.origin = {-60.0f, 70.0f};
    f.nx = 281;
    f.nz = 121;
    for (int z = 0; z < f.nz; ++z) {
        for (int x = 0; x < f.nx; ++x) {
            const nu::Vec2 p = f.origin + nu::Vec2{static_cast<float>(x), static_cast<float>(z)} * ChainFloor::kCell;
            f.height.push_back(4.0f + 1.6f * std::sin(p.x * 0.31f) * std::cos(p.y * 0.27f) + (std::sin(p.x * 0.8f + p.y * 0.5f) > 0.3f ? 0.7f : 0.0f));
            f.ink.push_back(-50.0f);
        }
    }
    return f;
}

struct Shape {
    float longest = 0.0f;  ///< Of its links, in pitches.
    float shortest = 10.0f;
    float tightest = 10.0f; ///< Joints two links apart, in pitches.
    float fastest = 0.0f;
    float deepest = 10.0f;  ///< Over the ground.
    float inDrum = 10.0f;   ///< How near a link's middle comes to the drum's axle, in its groove.
};

void measure(const BridgeChain& chain, const Rig& rig, const ChainFloor& floor, Shape& s) {
    for (size_t i = 0; i < chain.links(); ++i) {
        const nu::Mat4 m = chain.link(i, 0.0f);
        REQUIRE(std::isfinite(m[3].x + m[3].y + m[3].z + m[0].x + m[1].y));
        const float len = glm::distance(chain.joint(i), chain.joint(i + 1)) / chain.pitch();
        s.longest = std::max(s.longest, len);
        s.shortest = std::min(s.shortest, len);
        if (i + 2 <= chain.links()) {
            s.tightest = std::min(s.tightest, glm::distance(chain.joint(i), chain.joint(i + 2)) / chain.pitch());
        }
        s.fastest = std::max(s.fastest, glm::distance(nu::Vec3{m[3]}, nu::Vec3{chain.link(i, kStep)[3]}) / kStep);
        s.deepest = std::min(s.deepest, chain.joint(i).y - floor.at(floor.height, {chain.joint(i).x, chain.joint(i).z}));
        if (std::abs(m[3].y - rig.foot.y - kDrumHeight) < 0.6f) {
            s.inDrum = std::min(s.inDrum, glm::distance(nu::Vec2{m[3].x, m[3].z}, nu::Vec2{rig.foot.x, rig.foot.z}));
        }
    }
}

} // namespace

TEST_CASE("bridge chain: it hangs from its anchor round the drum to the leaf, still, and nothing of it is stretched") {
    const ChainFloor floor = rollingFloor();
    for (const Rig& rig : {kWest, kEast}) {
        BridgeChain chain;
        chain.hang(rig.shackle, rig.foot, 3.14159f, rig.ring(0.0f), 1.5f);
        CHECK(chain.still());
        CHECK(glm::distance(chain.joint(0), rig.shackle) < 1.0e-3f);
        CHECK(glm::distance(chain.joint(chain.links()), rig.ring(0.0f)) < 1.0e-3f);
        CHECK(chain.pitch() == doctest::Approx(kTollPitch).epsilon(0.012));
        Shape s;
        measure(chain, rig, floor, s);
        CHECK(s.longest < 1.01f);
        CHECK(s.shortest > 0.99f);
        CHECK(s.inDrum > 0.75f);
        float low = 0.0f; // below the straight line
        for (size_t i = 0; i < chain.links() - 8; ++i) {
            const float t = glm::distance(nu::Vec2{chain.joint(i).x, chain.joint(i).z}, nu::Vec2{rig.shackle.x, rig.shackle.z}) /
                            glm::distance(nu::Vec2{rig.foot.x, rig.foot.z}, nu::Vec2{rig.shackle.x, rig.shackle.z});
            low = std::max(low, glm::mix(rig.shackle.y, rig.foot.y + kDrumHeight, t) - chain.joint(i).y);
        }
        MESSAGE("links ", chain.links(), ", sag ", low, ", from the axle ", s.inDrum);
        CHECK(low < 2.0f);
        const nu::Mat4 before = chain.link(20, 0.0f);
        for (int k = 0; k < 30; ++k) {
            CHECK(chain.step(kStep, rig.ring(0.0f), false, &floor).empty());
        }
        CHECK(glm::distance(nu::Vec3{before[3]}, nu::Vec3{chain.link(20, 0.0f)[3]}) < 1.0e-5f);
    }
}

TEST_CASE("bridge chain: cut at the anchor it falls as a chain falls, and the drum still holds the leaf's end") {
    const ChainFloor floor = rollingFloor();
    for (const Rig& rig : {kWest, kEast}) {
        BridgeChain chain;
        chain.hang(rig.shackle, rig.foot, 3.14159f, rig.ring(0.0f), 1.5f);
        const nu::Vec3 held = chain.joint(chain.links() - 2);
        const size_t links = chain.links();
        chain.snap();
        CHECK(glm::distance(chain.joint(0), rig.shackle) < 1.0e-3f); // it does not jump
        Shape s;
        size_t landings = 0;
        float rest = 0.0f;
        const auto began = std::chrono::steady_clock::now();
        for (float t = 0.0f; t < 18.0f && !chain.still(); t += kStep) {
            landings += chain.step(kStep, rig.ring(0.0f), false, &floor).size();
            measure(chain, rig, floor, s);
            rest = t;
        }
        const double cost = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count() / (rest / kStep);
        MESSAGE("rest after ", rest, " s, ", landings, " landings, longest ", s.longest, ", shortest ", s.shortest, ", tightest ", s.tightest, ", fastest ", s.fastest,
                ", over the ground ", s.deepest, ", ", cost, " ms a step");
        CHECK(chain.still());
        CHECK(chain.links() == links);
        CHECK(rest < 14.5f);
        CHECK(landings > 15);
        CHECK(s.longest < 1.03f);
        CHECK(s.shortest > 0.98f);
        CHECK(s.tightest > 1.0f);
        CHECK(s.fastest < 32.0f);
        CHECK(s.deepest > 0.0f);
        CHECK(s.inDrum > 0.75f);
        CHECK(glm::distance(chain.joint(links - 2), held) < 0.25f);
        size_t down = 0;
        for (size_t i = 0; i < links; ++i) {
            down += chain.joint(i).y - floor.at(floor.height, {chain.joint(i).x, chain.joint(i).z}) < 0.6f ? 1 : 0;
        }
        CHECK(down > links / 4); // the rest hangs from the drum in a long bow
    }
}

TEST_CASE("bridge chain: the falling leaf drags the loose end over the drum") {
    const ChainFloor floor = rollingFloor();
    for (const Rig& rig : {kWest, kEast}) {
        BridgeChain chain;
        chain.hang(rig.shackle, rig.foot, 3.14159f, rig.ring(0.0f), 1.5f);
        chain.snap();
        for (int k = 0; k < 90; ++k) {
            (void)chain.step(kStep, rig.ring(0.0f), false, &floor);
        }
        Shape s;
        float spin = 0.0f;
        for (float t = 0.0f; t < kBridgeLength + 12.0f; t += kStep) {
            (void)chain.step(kStep, rig.ring(bridgeDown(t + kStep)), bridgeDrumsRun(t), &floor);
            measure(chain, rig, floor, s);
            spin = std::max(spin, std::abs(chain.drumSpeed()));
        }
        MESSAGE("turned ", chain.drumTurn(0.0f), ", spin ", spin, ", longest ", s.longest, ", shortest ", s.shortest, ", tightest ", s.tightest, ", fastest ", s.fastest,
                ", from the axle ", s.inDrum, ", over the ground ", s.deepest);
        CHECK(chain.still());
        CHECK(s.longest < 1.04f);
        CHECK(s.shortest > 0.97f);
        CHECK(s.tightest > 1.0f);
        CHECK(s.fastest < 34.0f);
        CHECK(s.inDrum > 0.72f);
        CHECK(std::abs(chain.drumTurn(0.0f)) * kDrumRadius > 11.0f); // that much of it went over
        CHECK(glm::distance(chain.joint(chain.links()), rig.ring(1.0f)) < 0.01f);
    }
}
