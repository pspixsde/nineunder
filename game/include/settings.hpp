#pragma once

namespace nine {

enum class SettingsTab {
    General,
    Audio,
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
};

} // namespace nine
