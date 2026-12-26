#include "input_actions.hpp"

namespace nine {
namespace {

struct ActionInfo {
    const char* name;
    const char* settingsKey;
    nu::InputBinding defaultBinding;
};

using nu::InputBinding;
using nu::Key;
using nu::MouseButton;

constexpr std::array<ActionInfo, kActionCount> kActions{{
    {"Move forward", "bind_move_forward", InputBinding::key(Key::W)},
    {"Move back", "bind_move_back", InputBinding::key(Key::S)},
    {"Move left", "bind_move_left", InputBinding::key(Key::A)},
    {"Move right", "bind_move_right", InputBinding::key(Key::D)},
    {"Fire", "bind_fire", InputBinding::mouse(MouseButton::Left)},
    {"Reload", "bind_reload", InputBinding::key(Key::R)},
    {"Lava Wave", "bind_melee", InputBinding::key(Key::Q)},
    {"Dash", "bind_dash", InputBinding::key(Key::LeftShift)},
    {"Barrier", "bind_barrier", InputBinding::key(Key::E)},
    {"Ultimate", "bind_ultimate", InputBinding::key(Key::Space)},
    {"Finisher", "bind_finisher", InputBinding::mouse(MouseButton::Right)},
    {"Skill tree", "bind_skill_tree", InputBinding::key(Key::Tab)},
    {"Take / use", "bind_interact", InputBinding::key(Key::F)},
    {"Vestige 1", "bind_vestige_1", InputBinding::key(Key::Num1)},
    {"Vestige 2", "bind_vestige_2", InputBinding::key(Key::Num2)},
    {"Vestiges", "bind_vestiges", InputBinding::key(Key::V)},
}};

} // namespace

InputBindings defaultInputBindings() {
    InputBindings b;
    for (size_t i = 0; i < kActionCount; ++i) {
        b.bind[i] = kActions[i].defaultBinding;
    }
    return b;
}

const char* actionName(Action action) {
    return kActions[static_cast<size_t>(action)].name;
}

const char* actionSettingsKey(Action action) {
    return kActions[static_cast<size_t>(action)].settingsKey;
}

bool isReservedBinding(nu::InputBinding binding) {
    if (binding.device != InputBinding::Device::Key) {
        return false;
    }
    const auto key = static_cast<Key>(binding.code);
    return key == Key::Escape || key == Key::F1 || key == Key::F2 || key == Key::F11 || key == Key::F12;
}

std::vector<Action> conflictsWith(const InputBindings& bindings, Action action) {
    std::vector<Action> out;
    const InputBinding mine = bindings[action];
    if (!mine.valid()) {
        return out;
    }
    for (size_t i = 0; i < kActionCount; ++i) {
        const auto other = static_cast<Action>(i);
        if (other != action && bindings.bind[i] == mine) {
            out.push_back(other);
        }
    }
    return out;
}

bool hasConflicts(const InputBindings& bindings) {
    for (size_t i = 0; i < kActionCount; ++i) {
        if (!conflictsWith(bindings, static_cast<Action>(i)).empty()) {
            return true;
        }
    }
    return false;
}

} // namespace nine
