#include "nu/platform/filesystem.hpp"

#include <doctest/doctest.h>

TEST_CASE("key/value text round-trips") {
    const nu::KeyValues values{{"fullscreen", "1"}, {"master_volume", "0.75"}, {"name", "a b"}};
    const nu::KeyValues parsed = nu::parseKeyValues(nu::formatKeyValues(values));
    CHECK(parsed == values);
}

TEST_CASE("key/value parsing skips comments, blanks and junk; trims; last duplicate wins") {
    const nu::KeyValues parsed = nu::parseKeyValues("# comment\r\n\r\n  gui_scale =  1.5 \r\nno equals here\n"
                                                    "; also comment\n = no key\ngui_scale=2\n");
    REQUIRE(parsed.size() == 2);
    CHECK(parsed[0].first == "gui_scale");
    CHECK(parsed[0].second == "1.5");
    CHECK(nu::findValue(parsed, "gui_scale") == std::optional<std::string>{"2"});
    CHECK_FALSE(nu::findValue(parsed, "missing").has_value());
}
