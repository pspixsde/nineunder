#pragma once

#include "settings.hpp"

namespace nine::ui {

enum class MainMenuAction { None, Play, Settings, MapEditor, Quit };
enum class PauseAction { None, Resume, Settings, MainMenu };
enum class DeathAction { None, Retry, MainMenu };

struct SettingsResult {
    bool back = false;
    bool sensitivityChanged = false;
    bool volumeChanged = false;
    bool scaleChanged = false;
    bool fullscreenChanged = false;
    int bindAction = -1;       ///< Controls tab: index of the Action whose binding button was clicked.
    bool resetControls = false; ///< Controls tab: RESET TO DEFAULTS clicked.
};

/// What the Controls tab shows besides the bindings themselves.
struct ControlsView {
    int capturing = -1;      ///< Action waiting for a key ("Press a key..."), or -1.
    const char* notice = ""; ///< One line under the list (reserved key, reset, conflict).
};

/// `time` drives ambient animation (drifting embers). The 3D arena renders behind it.
[[nodiscard]] MainMenuAction drawMainMenu(float scale, float time);
[[nodiscard]] PauseAction drawPauseMenu(float scale);
inline constexpr float kDeathTitleAt = 2.6f; ///< He is down (player_animator.hpp: kDeathDown),
inline constexpr float kDeathMenuAt = 3.3f;  ///< and there is something to choose.
/// `elapsed` = seconds since death; stages the fade-in. `place` = where he fell (may be empty).
[[nodiscard]] DeathAction drawDeathMenu(float scale, float elapsed, float time, const char* place);
/// `overScene` darkens the backdrop more (opened from pause rather than the main menu).
[[nodiscard]] SettingsResult drawSettingsMenu(GameSettings& settings, SettingsTab& tab, float scale, bool overScene,
                                             const ControlsView& controls);
/// Full-screen black fade used for screen transitions (alpha 0..1).
void drawScreenFade(float alpha);

} // namespace nine::ui
