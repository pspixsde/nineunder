#include "cutscene.hpp"
#include "den_chains.hpp"
#include "nu/assets/gltf_loader.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>

using namespace nine;

namespace {

constexpr float kStep = 1.0f / 60.0f;
constexpr float kLinkBelow = 0.25f; ///< A link reaches this far below its middle: (.33 + .13) of .46 in kit_den.py, at the den's scale.
constexpr float kBruteWalks = 2.80f; ///< The highest point of a Brute, coffin and all, on his way out.

/// One of the twins, in the den's own space.
struct Twin {
    explicit Twin(bool m) : mirrored(m), data(nu::loadGltf(std::filesystem::path(NU_TEST_SOURCE_DIR) / "assets/models/character" / (m ? "chr_warden_twin_moves.glb" : "chr_warden_moves.glb"))) {
        REQUIRE(data);
        const auto it = std::find_if(data->animations.begin(), data->animations.end(), [](const auto& c) { return c.name == "emerge"; });
        REQUIRE(it != data->animations.end());
        clip = &*it;
    }
    nu::Vec3 joint(const char* name, float t, const nu::Vec4& at = {0.0f, 0.0f, 0.0f, 1.0f}) {
        nu::Pose pose;
        nu::sampleClip(data->skeleton, *clip, t, false, pose);
        nu::computeSkinPalette(data->skeleton, pose, globals, palette);
        const int i = data->skeleton.find(name);
        REQUIRE(i >= 0);
        return nu::Vec3{globals[static_cast<size_t>(i)] * at} * (kWardenHeight / 3.0f) + emergeSpot(t, twinSide(mirrored));
    }
    nu::Vec3 notch(float t) { return joint("axe", t, axeNotch(mirrored)); }

    bool mirrored;
    decltype(nu::loadGltf(std::filesystem::path{})) data;
    const nu::AnimationClip* clip = nullptr;
    std::vector<nu::Mat4> globals, palette;
};

/// The longest stretch between the middles of two links that follow each other, over `count` links from `first`.
float widest(const DenChains& chains, size_t first, size_t count) {
    float most = 0.0f;
    for (size_t i = first + 1; i < first + count; ++i) {
        most = std::max(most, glm::distance(nu::Vec3{chains.link(i - 1, 0.0f)[3]}, nu::Vec3{chains.link(i, 0.0f)[3]}));
    }
    return most;
}

} // namespace

TEST_CASE("The den's chains hang still, whole, and clear of a Brute's head") {
    DenChains chains;
    CHECK(chains.still());
    CHECK(chains.lowest() - kLinkBelow > kBruteWalks + 0.1f);
    CHECK(chains.lowest() < 3.6f); // they do hang
    const auto first = chains.link(12, 0.0f);
    for (int i = 0; i < 120; ++i) {
        CHECK(chains.step(kStep).empty());
    }
    CHECK(glm::distance(nu::Vec3{first[3]}, nu::Vec3{chains.link(12, 0.0f)[3]}) == doctest::Approx(0.0f));
}

TEST_CASE("The twins hook both chains, haul them taut and tear them down") {
    Twin him(false);
    Twin brother(true);
    CHECK(him.clip->duration == doctest::Approx(kEmergeSeconds).epsilon(0.005));
    DenChains chains;
    const size_t links = chains.links();
    std::vector<DenChains::Break> broke;
    float slackest = 0.0f;
    float tautest = 1.0e9f;
    float low = 1.0e9f;
    float ends = 0.0f;
    float stretch = 0.0f;
    float fastest = 0.0f;
    for (float t = 0.0f; t < kEmergeSeconds + 6.0f; t += kStep) {
        CAPTURE(t);
        const float late = t - kTwinBehind;
        const float a = std::min(t, kEmergeSeconds);
        const float b = std::clamp(late, 0.0f, kEmergeSeconds);
        const std::array<DenChains::Hauler, 2> twins{{{him.notch(a), a}, {brother.notch(b), b}}};
        if (t < kEmergeHook) { // it comes over the chains, not through them
            CHECK(chains.still());
        }
        const auto now = chains.step(kStep, twins);
        broke.insert(broke.end(), now.begin(), now.end());
        if (t < kEmergeBreaks[0]) {
            low = std::min(low, chains.lowest());
        }
        if (t > kEmergeBreaks[0] + 0.3f && t < kEmergeBreaks[1]) { // how far the lower one is drawn, pier to axe
            const nu::Vec3 end = twins[0].notch;
            const float held = glm::distance(end, nu::Vec3{4.70f, 4.58f, 0.42f});
            slackest = std::max(slackest, held);
            tautest = std::min(tautest, held);
            stretch = std::max(stretch, widest(chains, 26, 26));
        }
        for (size_t i = 0; i < chains.links(); ++i) {
            const nu::Mat4 m = chains.link(i, 0.0f);
            REQUIRE(std::isfinite(m[3].x + m[3].y + m[3].z + m[0].x + m[1].y));
            REQUIRE(m[3].y > 0.0f);
            REQUIRE(glm::length(nu::Vec3{m[3]}) < 14.0f);
            fastest = std::max(fastest, glm::distance(nu::Vec3{m[3]}, nu::Vec3{chains.link(i, kStep)[3]}) / kStep);
        }
        ends = chains.lowest();
    }
    MESSAGE("held ", tautest, " .. ", slackest, ", links apart ", stretch, ", lowest before a break ", low, ", fastest ", fastest);
    CHECK(chains.links() == links);
    CHECK(broke.size() == 4);
    CHECK(std::count_if(broke.begin(), broke.end(), [](const auto& b) { return b.chain == 0; }) == 2);
    CHECK(low > 2.4f);
    CHECK(stretch < 0.44f);
    CHECK(fastest < 22.0f);
    CHECK(ends < 0.12f); // what was between the axes lies in the yard
    CHECK(chains.still());
}

TEST_CASE("A skipped scene leaves the chains down and at rest") {
    DenChains chains;
    chains.tearDown();
    CHECK(chains.still());
    CHECK(chains.lowest() < 0.12f);
    chains.hang();
    CHECK(chains.lowest() - kLinkBelow > kBruteWalks + 0.1f);
}

TEST_CASE("The twins pass each other, the lintel and the piers without touching them") {
    for (const bool mirrored : {false, true}) {
        CAPTURE(mirrored);
        Twin him(mirrored);
        const float side = twinSide(mirrored);
        const float horn = mirrored ? -1.0f : 1.0f;
        for (float t = 0.0f; t <= kEmergeSeconds; t += 0.05f) {
            CAPTURE(t);
            const nu::Vec3 lantern = him.joint("lantern", t);
            CHECK(lantern.x * side > 0.0f); // on the side of the wall...
            CHECK((lantern.z > 0.6f || std::abs(lantern.x) < 3.9f)); // ...and clear of it
            for (const nu::Vec4& edge : {nu::Vec4{0.46f * horn, 0.84f, 0.92f, 1.0f}, nu::Vec4{0.44f * horn, 0.80f, 2.22f, 1.0f}}) {
                const nu::Vec3 at = him.joint("axe", t, edge);
                CHECK(at.x * side > 0.1f);
                CHECK((at.z > 0.6f || at.y < 6.03f));
                CHECK(at.y > 0.0f);
            }
        }
    }
}
