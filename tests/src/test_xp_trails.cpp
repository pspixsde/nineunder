#include "xp_trails.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>

namespace {

nine::XpGoal standing(const nu::Vec3& feet) {
    nine::XpGoal g;
    g.feet = feet;
    for (int i = 0; i < 2; ++i) {
        const float side = i == 0 ? -0.2f : 0.2f;
        g.legs[static_cast<size_t>(i)] = {feet + nu::Vec3{side, 1.0f, 0.0f}, feet + nu::Vec3{side, 0.55f, 0.0f}, feet + nu::Vec3{side, 0.1f, 0.0f}};
    }
    g.core = feet + nu::Vec3{0.0f, 1.6f, 0.0f};
    return g;
}

const auto kFlat = [](const nu::Vec3&) { return 0.0f; };

} // namespace

TEST_CASE("xp trails: more XP shows more, and brighter, but never floods") {
    CHECK(nine::xpLook(0).bits == 0);
    CHECK(nine::xpLook(1).bits == 1);  // an urn
    CHECK(nine::xpLook(2).bits == 2);  // a cage
    int bits = 0;
    float heat = 0.0f;
    for (const int xp : {1, 2, 10, 15, 30, 190}) {
        const nine::XpLook look = nine::xpLook(xp);
        CHECK(look.bits > bits);
        CHECK(look.heat > heat);
        bits = look.bits;
        heat = look.heat;
    }
    CHECK(bits >= 35);
    CHECK(bits <= 50);
}

TEST_CASE("xp trails: a bit goes down to the ground, along it and up into him") {
    nine::XpTrails trails;
    const nine::XpGoal him = standing({6.0f, 0.0f, 0.0f});
    trails.add({0.0f, 0.5f, 0.0f}, nine::xpLook(10), 6.0f, 1);
    bool crawled = false;
    float strayed = 0.0f;
    float seconds = 0.0f;
    while (!trails.bits().empty() && seconds < 5.0f) {
        trails.update(1.0f / 60.0f, him, kFlat);
        seconds += 1.0f / 60.0f;
        for (const nine::XpBit& b : trails.bits()) {
            if (b.way == nine::XpBit::Way::Crawl) {
                crawled = true;
                CHECK(b.position.y < 0.1f); // on the ground all the way
                strayed = std::max(strayed, std::abs(b.position.z));
            }
        }
    }
    CHECK(crawled);
    CHECK(strayed > 0.1f); // a beetle, not an arrow
    CHECK(seconds > 1.0f);
    CHECK(seconds < 2.6f);
    CHECK(trails.warmth() > 0.0f);
}

TEST_CASE("xp trails: they reach him from afar, up a terrace and while he runs") {
    const auto terrace = [](const nu::Vec3& p) { return p.x > 10.0f ? 1.2f : 0.0f; };
    nine::XpTrails trails;
    for (int i = 0; i < 40; ++i) {
        trails.add({0.0f, 0.3f, 0.1f * static_cast<float>(i)}, nine::xpLook(190), 40.0f, 1);
    }
    nu::Vec3 feet{40.0f, 1.2f, 0.0f};
    float seconds = 0.0f;
    size_t missed = 0;
    while (!trails.bits().empty() && seconds < 6.0f) {
        feet.x += 6.0f / 60.0f; // away from them
        for (const nine::XpBit& b : trails.bits()) {
            missed += b.age > nine::kXpLongest - 0.05f ? 1 : 0;
        }
        trails.update(1.0f / 60.0f, standing(feet), terrace);
        seconds += 1.0f / 60.0f;
    }
    CHECK(trails.bits().empty());
    CHECK(missed == 0); // none had to be taken out of the world on the way
}
