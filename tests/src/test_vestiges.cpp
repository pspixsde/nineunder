#include "vestiges.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <set>

using nine::HeldVestige;
using nine::RunState;
using nine::Tuning;
using nine::Vestige;
using nine::VestigeOffer;
using nine::VestigeWant;

namespace {

nine::VestigeBook shippedBook() {
    nine::VestigeBook book;
    std::vector<std::string> warnings;
    std::string error;
    REQUIRE(nine::loadVestiges(std::filesystem::path{NU_TEST_SOURCE_DIR} / "assets/data/vestiges.json", book, warnings, error));
    for (const std::string& w : warnings) {
        INFO(w);
        CHECK(false);
    }
    return book;
}

HeldVestige stone(Vestige v, int rank = 1) {
    return {nine::vestigeId(v), rank, 0.0f};
}

/// Takes whatever he can, burns the rest.
void takeOrBurn(const HeldVestige& found, RunState& run, const Tuning& tuning, int& fused) {
    const nine::VestigeDeal deal = nine::vestigeDeal(found, run, tuning);
    if (deal.offer == VestigeOffer::Take || deal.offer == VestigeOffer::Fuse || deal.offer == VestigeOffer::Trade) {
        fused += deal.offer == VestigeOffer::Fuse ? 1 : 0;
        nine::takeVestige(found, run, tuning);
    } else {
        run.nox += nine::burnWorth(found.rank, tuning);
    }
}

} // namespace

TEST_CASE("vestiges: the shipped file has all of them, with texts that fill in") {
    const nine::VestigeBook book = shippedBook();
    const Tuning tuning;
    std::set<std::string> names;
    for (size_t i = 0; i < nine::kVestigeCount; ++i) {
        const auto v = static_cast<Vestige>(i);
        CHECK(names.insert(book[v].name).second);
        CHECK_FALSE(book[v].line.empty());
        CHECK(nine::vestigeFromId(nine::vestigeId(v)) == v);
        std::set<std::string> texts;
        for (int rank = 1; rank <= nine::kVestigeRanks; ++rank) {
            const std::string text = nine::describeVestige(book[v].desc, tuning, rank);
            INFO(text);
            CHECK(text.find_first_of("?{}@") == std::string::npos); // no unknown key left
            texts.insert(text);
        }
        CHECK(texts.size() == 3); // every rank is worth something
        for (const auto& stroke : book[v].rune) {
            for (const nu::Vec2& p : stroke) {
                CHECK(std::max(std::abs(p.x), std::abs(p.y)) <= 1.0f);
            }
        }
    }
    CHECK(book.sites.size() >= 4);
}

TEST_CASE("vestiges: broken data is reported, not fatal") {
    nine::VestigeBook book;
    std::vector<std::string> warnings;
    std::string error;
    CHECK_FALSE(nine::parseVestiges("{", book, warnings, error));
    CHECK_FALSE(error.empty());
    CHECK(nine::parseVestiges(R"({"vestiges": [{"id": "nope"}], "sites": [{"at": [1]}]})", book, warnings, error));
    CHECK(warnings.size() == 2 + nine::kVestigeCount);
    CHECK(book.sites.empty());
}

TEST_CASE("vestiges: two of a kind and some Nox make one of the next rank") {
    const Tuning tuning;
    RunState run = nine::newRunState(100.0f);
    CHECK_FALSE(nine::takeVestige(stone(Vestige::TollLink), run, tuning));
    CHECK(nine::rankOf(run.vestiges, Vestige::TollLink) == 1);

    // No Nox: the stone stays where it is.
    CHECK(nine::vestigeDeal(stone(Vestige::TollLink), run, tuning).offer == VestigeOffer::FusePoor);
    CHECK_FALSE(nine::takeVestige(stone(Vestige::TollLink), run, tuning));
    CHECK(nine::rankOf(run.vestiges, Vestige::TollLink) == 1);

    run.nox = tuning.vestiges.fuseRestless + tuning.vestiges.fuseUnbroken;
    nine::takeVestige(stone(Vestige::TollLink), run, tuning);
    CHECK(nine::rankOf(run.vestiges, Vestige::TollLink) == 2);
    CHECK(run.nox == tuning.vestiges.fuseUnbroken);
    nine::takeVestige(stone(Vestige::TollLink), run, tuning);
    CHECK(nine::rankOf(run.vestiges, Vestige::TollLink) == 3);
    CHECK(run.nox == 0);
    CHECK(nine::vestigeDeal(stone(Vestige::TollLink, 3), run, tuning).offer == VestigeOffer::Whole);
}

TEST_CASE("vestiges: a better one than his is worth taking even without Nox") {
    const Tuning tuning;
    RunState run = nine::newRunState(100.0f);
    nine::takeVestige(stone(Vestige::Undertow, 1), run, tuning);
    CHECK(nine::vestigeDeal(stone(Vestige::Undertow, 2), run, tuning).offer == VestigeOffer::Trade);
    const auto old = nine::takeVestige(stone(Vestige::Undertow, 2), run, tuning);
    REQUIRE(old);
    CHECK(old->rank == 1);
    CHECK(nine::rankOf(run.vestiges, Vestige::Undertow) == 2);
    // With Nox the two become one that is better than either.
    run.nox = 99;
    CHECK(nine::vestigeDeal(stone(Vestige::Undertow, 1), run, tuning).rank == 3);
}

TEST_CASE("vestiges: no more fit on him than he has slots, and nothing gets lost") {
    const Tuning tuning;
    RunState run = nine::newRunState(100.0f);
    nine::takeVestige(stone(Vestige::StoppedCount), run, tuning);
    HeldVestige used = stone(Vestige::Undertow);
    used.cooldown = 7.0f;
    nine::takeVestige(used, run, tuning);
    CHECK(nine::vestigeDeal(stone(Vestige::SunkPan), run, tuning).offer == VestigeOffer::Full);
    CHECK_FALSE(nine::takeVestige(stone(Vestige::SunkPan), run, tuning));
    CHECK(nine::rankOf(run.vestiges, Vestige::SunkPan) == 0);

    const HeldVestige out = nine::replaceVestige(stone(Vestige::SunkPan), {true, 1}, run);
    CHECK(out.id == used.id);
    CHECK(out.cooldown == 7.0f); // it goes with the stone
    CHECK(nine::slotOf(run.vestiges, Vestige::SunkPan) == nine::VestigeSlot{true, 1});

    for (const Vestige v : {Vestige::TollLink, Vestige::EndlessHunt, Vestige::HeldBreath, Vestige::FifthStroke}) {
        CHECK(nine::vestigeDeal(stone(v), run, tuning).offer == VestigeOffer::Take);
        nine::takeVestige(stone(v), run, tuning);
    }
    CHECK(nine::vestigeDeal(stone(Vestige::RiversCrust), run, tuning).offer == VestigeOffer::Full);
}

TEST_CASE("vestiges: burning one never pays for more than it takes to make one") {
    const Tuning tuning;
    CHECK(nine::burnWorth(1, tuning) > 0);
    CHECK(nine::burnWorth(2, tuning) <= nine::burnWorth(1, tuning) * 2 + nine::fuseCost(2, tuning));
    CHECK(nine::burnWorth(3, tuning) <= nine::burnWorth(2, tuning) + nine::burnWorth(1, tuning) + nine::fuseCost(3, tuning));
}

TEST_CASE("vestiges: chance keeps to the wanted sort, and never offers what is whole") {
    const Tuning tuning;
    std::mt19937 rng{7};
    RunState run = nine::newRunState(100.0f);
    nine::takeVestige(stone(Vestige::TollLink, 3), run, tuning);
    int ranks[4]{};
    for (int i = 0; i < 4000; ++i) {
        const HeldVestige a = nine::rollVestige(rng, run.vestiges, tuning, VestigeWant::Active);
        CHECK(nine::isActive(*nine::vestigeFromId(a.id)));
        const HeldVestige p = nine::rollVestige(rng, run.vestiges, tuning, VestigeWant::Passive);
        CHECK_FALSE(nine::isActive(*nine::vestigeFromId(p.id)));
        CHECK(p.id != nine::vestigeId(Vestige::TollLink));
        ++ranks[p.rank];
    }
    CHECK(ranks[1] > ranks[2]);
    CHECK(ranks[2] > ranks[3]);
    CHECK(ranks[3] > 0);
}

TEST_CASE("vestiges: the scales give back another of the same sort and rank") {
    const Tuning tuning;
    std::mt19937 rng{3};
    RunState run = nine::newRunState(100.0f);
    nine::takeVestige(stone(Vestige::TollLink, 2), run, tuning);
    nine::takeVestige(stone(Vestige::HeldBreath, 1), run, tuning);
    for (int i = 0; i < 200; ++i) {
        const auto got = nine::weighVestige(rng, stone(Vestige::TollLink, 2), run.vestiges);
        REQUIRE(got);
        CHECK(got->rank == 2);
        CHECK_FALSE(nine::isActive(*nine::vestigeFromId(got->id)));
        CHECK(got->id != nine::vestigeId(Vestige::TollLink));
        CHECK(got->id != nine::vestigeId(Vestige::HeldBreath));
    }
}

TEST_CASE("vestiges: a run through Arena I finds enough to fuse, and two runs differ") {
    // The five that always lie there, the three Brutes before the Threshold and what else falls on average (BALANCE.md).
    const Tuning tuning;
    const nine::VestigeBook book = shippedBook();
    int withTwin = 0;
    std::set<std::string> builds;
    constexpr int kRuns = 2000;
    for (int seed = 0; seed < kRuns; ++seed) {
        std::mt19937 rng{static_cast<uint32_t>(seed)};
        RunState run = nine::newRunState(100.0f);
        run.nox = 16; // what the levels pay before the den
        int fused = 0;
        for (const nine::VestigeSite& site : book.sites) {
            const VestigeWant want = site.slot == "active" ? VestigeWant::Active : site.slot == "passive" ? VestigeWant::Passive : VestigeWant::Any;
            takeOrBurn(nine::rollVestige(rng, run.vestiges, tuning, want), run, tuning, fused);
        }
        for (int i = 0; i < 5; ++i) {
            takeOrBurn(nine::rollVestige(rng, run.vestiges, tuning, VestigeWant::Any, i < 3 ? tuning.vestiges.bruteLuck : 0.0f), run, tuning, fused);
        }
        withTwin += fused > 0 ? 1 : 0;
        std::string build;
        for (size_t v = 0; v < nine::kVestigeCount; ++v) {
            build += static_cast<char>('0' + nine::rankOf(run.vestiges, static_cast<Vestige>(v)));
        }
        builds.insert(build);
        CHECK(run.nox >= 0);
    }
    MESSAGE("runs with a fusion: ", withTwin, " of ", kRuns, "; different builds: ", builds.size());
    CHECK(withTwin > kRuns * 9 / 10);
    CHECK(builds.size() > static_cast<size_t>(kRuns) / 2);
}
