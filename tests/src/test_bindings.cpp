#include "input_actions.hpp"

#include "nu/platform/input.hpp"

#include <doctest/doctest.h>

#include <set>
#include <string>

TEST_CASE("every key and mouse button round-trips through its settings id") {
    std::set<std::string> ids;
    for (uint16_t k = 1; k < static_cast<uint16_t>(nu::Key::Count); ++k) {
        const auto b = nu::InputBinding::key(static_cast<nu::Key>(k));
        const std::string id = nu::inputBindingId(b);
        INFO("key ", k, " id ", id);
        CHECK(id != "none");
        CHECK(std::string(nu::inputBindingName(b)) != "-");
        CHECK(ids.insert(id).second); // ids are unique
        nu::InputBinding back;
        REQUIRE(nu::parseInputBinding(id, back));
        CHECK(back == b);
    }
    for (uint8_t m = 0; m < static_cast<uint8_t>(nu::MouseButton::Count); ++m) {
        const auto b = nu::InputBinding::mouse(static_cast<nu::MouseButton>(m));
        const std::string id = nu::inputBindingId(b);
        INFO("mouse ", static_cast<int>(m), " id ", id);
        CHECK(ids.insert(id).second);
        nu::InputBinding back;
        REQUIRE(nu::parseInputBinding(id, back));
        CHECK(back == b);
    }
}

TEST_CASE("binding names and ids for common keys") {
    CHECK(nu::inputBindingId(nu::InputBinding::key(nu::Key::LeftShift)) == "key:left_shift");
    CHECK(std::string(nu::inputBindingName(nu::InputBinding::key(nu::Key::LeftShift))) == "Left Shift");
    CHECK(std::string(nu::inputBindingLabel(nu::InputBinding::key(nu::Key::LeftShift))) == "Shift");
    CHECK(std::string(nu::inputBindingLabel(nu::InputBinding::mouse(nu::MouseButton::X1))) == "M4");
    CHECK(nu::inputBindingId(nu::InputBinding{}) == "none");

    nu::InputBinding b = nu::InputBinding::key(nu::Key::Q);
    CHECK_FALSE(nu::parseInputBinding("key:nope", b));
    CHECK_FALSE(nu::parseInputBinding("garbage", b));
    CHECK(b == nu::InputBinding::key(nu::Key::Q)); // untouched on failure
}

TEST_CASE("default controls have no conflicts and match v0.7.1") {
    const nine::InputBindings d = nine::defaultInputBindings();
    CHECK_FALSE(nine::hasConflicts(d));
    CHECK(d[nine::Action::Fire] == nu::InputBinding::mouse(nu::MouseButton::Left));
    CHECK(d[nine::Action::Finisher] == nu::InputBinding::mouse(nu::MouseButton::Right));
    CHECK(d[nine::Action::Melee] == nu::InputBinding::key(nu::Key::Q));
    CHECK(d[nine::Action::Dash] == nu::InputBinding::key(nu::Key::LeftShift));
    CHECK(d[nine::Action::Barrier] == nu::InputBinding::key(nu::Key::E));
    CHECK(d[nine::Action::Ultimate] == nu::InputBinding::key(nu::Key::Space));
    CHECK(d[nine::Action::Reload] == nu::InputBinding::key(nu::Key::R));
    CHECK(d[nine::Action::SkillTree] == nu::InputBinding::key(nu::Key::Tab));
    for (size_t i = 0; i < nine::kActionCount; ++i) {
        CHECK_FALSE(nine::isReservedBinding(d.bind[i]));
    }
}

TEST_CASE("conflicts are found both ways") {
    nine::InputBindings b = nine::defaultInputBindings();
    b[nine::Action::Melee] = b[nine::Action::Dash];
    CHECK(nine::hasConflicts(b));
    const auto a = nine::conflictsWith(b, nine::Action::Melee);
    REQUIRE(a.size() == 1);
    CHECK(a[0] == nine::Action::Dash);
    const auto c = nine::conflictsWith(b, nine::Action::Dash);
    REQUIRE(c.size() == 1);
    CHECK(c[0] == nine::Action::Melee);
    CHECK(nine::conflictsWith(b, nine::Action::Fire).empty());
}

TEST_CASE("reserved keys") {
    CHECK(nine::isReservedBinding(nu::InputBinding::key(nu::Key::Escape)));
    CHECK(nine::isReservedBinding(nu::InputBinding::key(nu::Key::F11)));
    CHECK(nine::isReservedBinding(nu::InputBinding::key(nu::Key::F12)));
    CHECK_FALSE(nine::isReservedBinding(nu::InputBinding::key(nu::Key::F5)));
    CHECK_FALSE(nine::isReservedBinding(nu::InputBinding::mouse(nu::MouseButton::X2)));
}
