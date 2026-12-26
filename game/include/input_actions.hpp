#pragma once

// Named player actions and their (rebindable) keys. Gameplay reads actions, never raw keys.
// Esc, F11, F12 and the dev keys (F1 / F2) are fixed and cannot be bound.

#include "nu/platform/input.hpp"

#include <array>
#include <cstddef>
#include <vector>

namespace nine {

enum class Action : uint8_t {
    MoveForward,
    MoveBack,
    MoveLeft,
    MoveRight,
    Fire,
    Reload,
    Melee,    ///< Q
    Dash,     ///< Shift
    Barrier,  ///< E
    Ultimate, ///< Space
    Finisher, ///< Right mouse button, on a badly hurt Imp
    SkillTree,
    Interact,  ///< Take a vestige, use the great scales; held: burn it
    Vestige1,
    Vestige2,
    Vestiges,  ///< The screen that shows what he carries
    Count
};

inline constexpr size_t kActionCount = static_cast<size_t>(Action::Count);

/// One binding per action, keyboard and mouse only (the gamepad layout is fixed).
struct InputBindings {
    std::array<nu::InputBinding, kActionCount> bind{};

    [[nodiscard]] nu::InputBinding& operator[](Action a) { return bind[static_cast<size_t>(a)]; }
    [[nodiscard]] const nu::InputBinding& operator[](Action a) const { return bind[static_cast<size_t>(a)]; }
};

[[nodiscard]] InputBindings defaultInputBindings();
/// Shown in Settings → Controls ("Move forward", "Dash").
[[nodiscard]] const char* actionName(Action action);
/// Key in settings.ini ("bind_dash").
[[nodiscard]] const char* actionSettingsKey(Action action);
/// Keys that can never be bound (Esc, F1, F2, F11, F12).
[[nodiscard]] bool isReservedBinding(nu::InputBinding binding);
/// Other actions sharing `action`'s binding (empty when unbound or unique).
[[nodiscard]] std::vector<Action> conflictsWith(const InputBindings& bindings, Action action);
/// True when any two actions share a binding.
[[nodiscard]] bool hasConflicts(const InputBindings& bindings);

} // namespace nine
