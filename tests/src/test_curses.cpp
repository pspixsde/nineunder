#include "curses.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <set>

using nine::HeldCurse;
using nine::RunState;
using nine::Tuning;
using nine::Curse;
using nine::CurseOffer;
using nine::CurseWant;

namespace {

nine::CurseBook shippedBook() {
    nine::CurseBook book;
    std::vector<std::string> warnings;
    std::string error;
    REQUIRE(nine::loadCurses(std::filesystem::path{NU_TEST_SOURCE_DIR} / "assets/data/curses.json", book, warnings, error));
    for (const std::string& w : warnings) {
        INFO(w);
        CHECK(false);
    }
    return book;
}

HeldCurse stone(Curse v, int rank = 1) {
    return {nine::curseId(v), rank, 0.0f};
}

/// Takes whatever he can, burns the rest.
void takeOrBurn(const HeldCurse& found, RunState& run, const Tuning& tuning, int& fused) {
    const nine::CurseDeal deal = nine::curseDeal(found, run, tuning);
    if (deal.offer == CurseOffer::Take || deal.offer == CurseOffer::Fuse || deal.offer == CurseOffer::Trade) {
        fused += deal.offer == CurseOffer::Fuse ? 1 : 0;
        nine::takeCurse(found, run, tuning);
    } else {
        run.nox += nine::burnWorth(found.rank, tuning);
    }
}

} // namespace

TEST_CASE("curses: the shipped file has all of them, with texts that fill in") {
    const nine::CurseBook book = shippedBook();
    const Tuning tuning;
    std::set<std::string> names;
    for (size_t i = 0; i < nine::kCurseCount; ++i) {
        const auto v = static_cast<Curse>(i);
        CHECK(names.insert(book[v].name).second);
        CHECK_FALSE(book[v].line.empty());
        CHECK(nine::curseFromId(nine::curseId(v)) == v);
        std::set<std::string> texts;
        for (int rank = 1; rank <= nine::kCurseRanks; ++rank) {
            const std::string text = nine::describeCurse(book[v].desc, tuning, rank);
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

TEST_CASE("curses: broken data is reported, not fatal") {
    nine::CurseBook book;
    std::vector<std::string> warnings;
    std::string error;
    CHECK_FALSE(nine::parseCurses("{", book, warnings, error));
    CHECK_FALSE(error.empty());
    CHECK(nine::parseCurses(R"({"curses": [{"id": "nope"}], "sites": [{"at": [1]}]})", book, warnings, error));
    CHECK(warnings.size() == 2 + nine::kCurseCount);
    CHECK(book.sites.empty());
}

TEST_CASE("curses: two of a kind and some Nox make one of the next rank") {
    const Tuning tuning;
    RunState run = nine::newRunState(100.0f);
    CHECK_FALSE(nine::takeCurse(stone(Curse::TollLink), run, tuning));
    CHECK(nine::rankOf(run.curses, Curse::TollLink) == 1);

    // No Nox: the stone stays where it is.
    CHECK(nine::curseDeal(stone(Curse::TollLink), run, tuning).offer == CurseOffer::FusePoor);
    CHECK_FALSE(nine::takeCurse(stone(Curse::TollLink), run, tuning));
    CHECK(nine::rankOf(run.curses, Curse::TollLink) == 1);

    run.nox = tuning.curses.fuseRestless + tuning.curses.fuseUnbroken;
    nine::takeCurse(stone(Curse::TollLink), run, tuning);
    CHECK(nine::rankOf(run.curses, Curse::TollLink) == 2);
    CHECK(run.nox == tuning.curses.fuseUnbroken);
    nine::takeCurse(stone(Curse::TollLink), run, tuning);
    CHECK(nine::rankOf(run.curses, Curse::TollLink) == 3);
    CHECK(run.nox == 0);
    CHECK(nine::curseDeal(stone(Curse::TollLink, 3), run, tuning).offer == CurseOffer::Whole);
}

TEST_CASE("curses: a better one than his is worth taking even without Nox") {
    const Tuning tuning;
    RunState run = nine::newRunState(100.0f);
    nine::takeCurse(stone(Curse::Undertow, 1), run, tuning);
    CHECK(nine::curseDeal(stone(Curse::Undertow, 2), run, tuning).offer == CurseOffer::Trade);
    const auto old = nine::takeCurse(stone(Curse::Undertow, 2), run, tuning);
    REQUIRE(old);
    CHECK(old->rank == 1);
    CHECK(nine::rankOf(run.curses, Curse::Undertow) == 2);
    // With Nox the two become one that is better than either.
    run.nox = 99;
    CHECK(nine::curseDeal(stone(Curse::Undertow, 1), run, tuning).rank == 3);
}

TEST_CASE("curses: no more fit on him than he has slots, and nothing gets lost") {
    const Tuning tuning;
    RunState run = nine::newRunState(100.0f);
    nine::takeCurse(stone(Curse::StoppedCount), run, tuning);
    HeldCurse used = stone(Curse::Undertow);
    used.cooldown = 7.0f;
    nine::takeCurse(used, run, tuning);
    CHECK(nine::curseDeal(stone(Curse::SunkPan), run, tuning).offer == CurseOffer::Full);
    CHECK_FALSE(nine::takeCurse(stone(Curse::SunkPan), run, tuning));
    CHECK(nine::rankOf(run.curses, Curse::SunkPan) == 0);

    const HeldCurse out = nine::replaceCurse(stone(Curse::SunkPan), {true, 1}, run);
    CHECK(out.id == used.id);
    CHECK(out.cooldown == 7.0f); // it goes with the stone
    CHECK(nine::slotOf(run.curses, Curse::SunkPan) == nine::CurseSlot{true, 1});

    for (const Curse v : {Curse::TollLink, Curse::EndlessHunt, Curse::HeldBreath, Curse::FifthStroke}) {
        CHECK(nine::curseDeal(stone(v), run, tuning).offer == CurseOffer::Take);
        nine::takeCurse(stone(v), run, tuning);
    }
    CHECK(nine::curseDeal(stone(Curse::RiversCrust), run, tuning).offer == CurseOffer::Full);
}

TEST_CASE("curses: burning one never pays for more than it takes to make one") {
    const Tuning tuning;
    CHECK(nine::burnWorth(1, tuning) > 0);
    CHECK(nine::burnWorth(2, tuning) <= nine::burnWorth(1, tuning) * 2 + nine::fuseCost(2, tuning));
    CHECK(nine::burnWorth(3, tuning) <= nine::burnWorth(2, tuning) + nine::burnWorth(1, tuning) + nine::fuseCost(3, tuning));
}

TEST_CASE("curses: chance keeps to the wanted sort, and never offers what is whole") {
    const Tuning tuning;
    std::mt19937 rng{7};
    RunState run = nine::newRunState(100.0f);
    nine::takeCurse(stone(Curse::TollLink, 3), run, tuning);
    int ranks[4]{};
    for (int i = 0; i < 4000; ++i) {
        const HeldCurse a = nine::rollCurse(rng, run.curses, tuning, CurseWant::Active);
        CHECK(nine::isActive(*nine::curseFromId(a.id)));
        const HeldCurse p = nine::rollCurse(rng, run.curses, tuning, CurseWant::Passive);
        CHECK_FALSE(nine::isActive(*nine::curseFromId(p.id)));
        CHECK(p.id != nine::curseId(Curse::TollLink));
        ++ranks[p.rank];
    }
    CHECK(ranks[1] > ranks[2]);
    CHECK(ranks[2] > ranks[3]);
    CHECK(ranks[3] > 0);
}

TEST_CASE("curses: the scales give back another of the same sort and rank") {
    const Tuning tuning;
    std::mt19937 rng{3};
    RunState run = nine::newRunState(100.0f);
    nine::takeCurse(stone(Curse::TollLink, 2), run, tuning);
    nine::takeCurse(stone(Curse::HeldBreath, 1), run, tuning);
    for (int i = 0; i < 200; ++i) {
        const auto got = nine::weighCurse(rng, stone(Curse::TollLink, 2), run.curses);
        REQUIRE(got);
        CHECK(got->rank == 2);
        CHECK_FALSE(nine::isActive(*nine::curseFromId(got->id)));
        CHECK(got->id != nine::curseId(Curse::TollLink));
        CHECK(got->id != nine::curseId(Curse::HeldBreath));
    }
}

TEST_CASE("curses: a run through Arena I finds enough to fuse, and two runs differ") {
    // The five that always lie there, the three Brutes before the Threshold and what else falls on average (BALANCE.md).
    const Tuning tuning;
    const nine::CurseBook book = shippedBook();
    int withTwin = 0;
    std::set<std::string> builds;
    constexpr int kRuns = 2000;
    for (int seed = 0; seed < kRuns; ++seed) {
        std::mt19937 rng{static_cast<uint32_t>(seed)};
        RunState run = nine::newRunState(100.0f);
        run.nox = 16; // what the levels pay before the den
        int fused = 0;
        for (const nine::CurseSite& site : book.sites) {
            const CurseWant want = site.slot == "active" ? CurseWant::Active : site.slot == "passive" ? CurseWant::Passive : CurseWant::Any;
            takeOrBurn(nine::rollCurse(rng, run.curses, tuning, want), run, tuning, fused);
        }
        for (int i = 0; i < 5; ++i) {
            takeOrBurn(nine::rollCurse(rng, run.curses, tuning, CurseWant::Any, i < 3 ? tuning.curses.bruteLuck : 0.0f), run, tuning, fused);
        }
        withTwin += fused > 0 ? 1 : 0;
        std::string build;
        for (size_t v = 0; v < nine::kCurseCount; ++v) {
            build += static_cast<char>('0' + nine::rankOf(run.curses, static_cast<Curse>(v)));
        }
        builds.insert(build);
        CHECK(run.nox >= 0);
    }
    MESSAGE("runs with a fusion: ", withTwin, " of ", kRuns, "; different builds: ", builds.size());
    CHECK(withTwin > kRuns * 9 / 10);
    CHECK(builds.size() > static_cast<size_t>(kRuns) / 2);
}
