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
};

/// `time` drives ambient animation (drifting embers). The 3D arena renders behind it.
[[nodiscard]] MainMenuAction drawMainMenu(float scale, float time);
[[nodiscard]] PauseAction drawPauseMenu(float scale);
/// `elapsed` = seconds since death; used to stage the fade-in.
[[nodiscard]] DeathAction drawDeathMenu(float scale, float elapsed);
/// `overScene` darkens the backdrop more (opened from pause rather than the main menu).
[[nodiscard]] SettingsResult drawSettingsMenu(GameSettings& settings, SettingsTab& tab, float scale, bool overScene);
/// Full-screen black fade used for screen transitions (alpha 0..1).
void drawScreenFade(float alpha);

} // namespace nine::ui
