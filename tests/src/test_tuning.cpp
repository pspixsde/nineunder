#include "tuning.hpp"

#include "nu/platform/filesystem.hpp"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <sstream>
#include <string>

namespace {

const std::filesystem::path kSourceDir{NU_TEST_SOURCE_DIR};

std::map<std::string, double> values(nine::Tuning& t) {
    std::map<std::string, double> out;
    for (const nine::TuningField& f : nine::tuningFields(t)) {
        out[f.key] = f.f != nullptr ? static_cast<double>(*f.f) : static_cast<double>(*f.i);
    }
    return out;
}

nine::Tuning shipped() {
    nine::Tuning t;
    std::vector<std::string> warnings;
    std::string error;
    REQUIRE(nine::loadTuning(kSourceDir / "assets/data/tuning.json", t, warnings, error));
    CHECK(warnings.empty());
    return t;
}

} // namespace

TEST_CASE("shipped tuning.json equals the built-in defaults") {
    nine::Tuning defaults;
    nine::Tuning file = shipped();
    const auto want = values(defaults);
    const auto got = values(file);
    REQUIRE(want.size() == got.size());
    for (const auto& [key, v] : want) {
        INFO(key);
        CHECK(got.at(key) == doctest::Approx(v).epsilon(1e-6));
    }
}

TEST_CASE("tuning parse: missing keys keep their value, others change") {
    nine::Tuning t;
    t.player.maxHp = 123.0f;
    std::vector<std::string> warnings;
    std::string error;
    REQUIRE(nine::parseTuning(R"({"player": {"fireball": {"speed": 10}}, "economy": {"noxPerLevel": 3}})", t,
                              warnings, error));
    CHECK(warnings.empty());
    CHECK(t.player.maxHp == 123.0f);
    CHECK(t.player.fireball.speed == 10.0f);
    CHECK(t.economy.noxPerLevel == 3);
}

TEST_CASE("tuning parse: wrong types and unknown keys warn and are skipped") {
    nine::Tuning t;
    std::vector<std::string> warnings;
    std::string error;
    REQUIRE(nine::parseTuning(
        R"({"_note": "comment", "player": {"maxHp": "lots", "clipSize": 6.5, "bogus": 1}, "enemies": {"imp": {"maxHp": 200}}})",
        t, warnings, error));
    CHECK(t.player.maxHp == 620.0f);
    CHECK(t.player.clipSize == 6);
    CHECK(t.enemies[0].maxHp == 200.0f);
    CHECK(warnings.size() == 3); // maxHp type, clipSize type, bogus
}

TEST_CASE("tuning parse: invalid JSON leaves the tuning untouched") {
    nine::Tuning t;
    t.player.fireball.speed = 99.0f;
    std::vector<std::string> warnings;
    std::string error;
    CHECK_FALSE(nine::parseTuning(R"({"player": { broken)", t, warnings, error));
    CHECK_FALSE(error.empty());
    CHECK(t.player.fireball.speed == 99.0f);
}

TEST_CASE("formatTuning round-trips and writes short decimals") {
    nine::Tuning a;
    a.abilities.lavaWave.knockback = 2.75f;
    const std::string text = nine::formatTuning(a);
    CHECK(text.find("0.32") != std::string::npos);
    CHECK(text.find("0.3199") == std::string::npos);

    nine::Tuning b;
    std::vector<std::string> warnings;
    std::string error;
    REQUIRE(nine::parseTuning(text, b, warnings, error));
    CHECK(warnings.empty());
    CHECK(values(a) == values(b));
}

TEST_CASE("BALANCE.md Current column matches tuning.json") {
    nine::Tuning t = shipped();
    const auto want = values(t);

    std::ifstream in(kSourceDir / "BALANCE.md");
    REQUIRE(in.good());
    // | Stat | `key` | Current | ...
    const std::regex row(R"(^\|[^|]*\|\s*`([A-Za-z0-9_.]+)`\s*\|\s*([^|]*?)\s*\|)");
    std::map<std::string, std::string> documented;
    std::string line;
    while (std::getline(in, line)) {
        std::smatch m;
        if (std::regex_search(line, m, row)) {
            documented[m[1].str()] = m[2].str();
        }
    }

    for (const auto& [key, current] : documented) {
        INFO("BALANCE.md row ", key, " (run scripts/sync_balance.ps1)");
        REQUIRE(want.contains(key));
        CHECK(std::stod(current) == doctest::Approx(want.at(key)).epsilon(1e-6));
    }
    for (const auto& [key, v] : want) {
        INFO("tuning key missing from BALANCE.md: ", key);
        CHECK(documented.contains(key));
    }
}
