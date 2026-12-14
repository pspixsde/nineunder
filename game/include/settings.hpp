#pragma once

#include "input_actions.hpp"

namespace nine {

enum class SettingsTab {
    General,
    Audio,
    Controls,
    Credits
};

struct GameSettings {
    float mouseSensitivity = 1.0f;
    bool showDamageNumbers = true;
    float masterVolume = 1.0f;
    float sfxVolume = 1.0f;      // also drives UI sounds
    float ambienceVolume = 0.8f;
    float musicVolume = 0.6f;
    float guiScale = 1.5f;
    bool fullscreen = false; // borderless, desktop resolution
    InputBindings controls = defaultInputBindings();
};

/// Reads `settings.ini` from the user data folder into `settings`; missing or bad values keep
/// what `settings` already holds. Returns false if there is no file yet.
bool loadSettings(GameSettings& settings);
/// Writes `settings.ini` to the user data folder.
void saveSettings(const GameSettings& settings);

} // namespace nine
