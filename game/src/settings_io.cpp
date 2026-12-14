#include "settings.hpp"

#include "nu/core/log.hpp"
#include "nu/platform/filesystem.hpp"

#include <algorithm>
#include <charconv>
#include <string>

namespace nine {
namespace {

std::filesystem::path settingsPath() {
    return nu::userDataDir("NineUnder", "NineUnder") / "settings.ini";
}

void readFloat(const nu::KeyValues& kv, const char* key, float& out, float lo, float hi) {
    const auto v = nu::findValue(kv, key);
    if (!v) {
        return;
    }
    float f = 0.0f;
    const auto [end, ec] = std::from_chars(v->data(), v->data() + v->size(), f);
    if (ec == std::errc{} && end == v->data() + v->size()) {
        out = std::clamp(f, lo, hi);
    }
}

void readBool(const nu::KeyValues& kv, const char* key, bool& out) {
    if (const auto v = nu::findValue(kv, key)) {
        if (*v == "1" || *v == "true") {
            out = true;
        } else if (*v == "0" || *v == "false") {
            out = false;
        }
    }
}

void readBindings(const nu::KeyValues& kv, InputBindings& controls) {
    for (size_t i = 0; i < kActionCount; ++i) {
        const auto action = static_cast<Action>(i);
        const auto v = nu::findValue(kv, actionSettingsKey(action));
        nu::InputBinding binding;
        if (v && nu::parseInputBinding(*v, binding) && !isReservedBinding(binding)) {
            controls[action] = binding;
        } else if (v) {
            NU_LOG_WARN("Settings: ignoring {} = {} (unknown or reserved key)", actionSettingsKey(action), *v);
        }
    }
}

std::string formatFloat(float f) {
    char buf[32];
    const auto [end, ec] = std::to_chars(buf, buf + sizeof(buf), f);
    return ec == std::errc{} ? std::string(buf, end) : std::string("0");
}

} // namespace

bool loadSettings(GameSettings& settings) {
    const auto path = settingsPath();
    if (!std::filesystem::exists(path)) {
        return false;
    }
    const auto text = nu::readTextFile(path);
    if (!text) {
        return false;
    }
    const nu::KeyValues kv = nu::parseKeyValues(*text);
    readFloat(kv, "mouse_sensitivity", settings.mouseSensitivity, 0.2f, 2.5f);
    readBool(kv, "damage_numbers", settings.showDamageNumbers);
    readFloat(kv, "master_volume", settings.masterVolume, 0.0f, 1.0f);
    readFloat(kv, "sfx_volume", settings.sfxVolume, 0.0f, 1.0f);
    readFloat(kv, "ambience_volume", settings.ambienceVolume, 0.0f, 1.0f);
    readFloat(kv, "music_volume", settings.musicVolume, 0.0f, 1.0f);
    readFloat(kv, "gui_scale", settings.guiScale, 0.75f, 2.5f);
    readBool(kv, "fullscreen", settings.fullscreen);
    readBindings(kv, settings.controls);
    NU_LOG_INFO("Settings loaded from {}", path.string());
    return true;
}

void saveSettings(const GameSettings& settings) {
    nu::KeyValues kv{
        {"mouse_sensitivity", formatFloat(settings.mouseSensitivity)},
        {"damage_numbers", settings.showDamageNumbers ? "1" : "0"},
        {"master_volume", formatFloat(settings.masterVolume)},
        {"sfx_volume", formatFloat(settings.sfxVolume)},
        {"ambience_volume", formatFloat(settings.ambienceVolume)},
        {"music_volume", formatFloat(settings.musicVolume)},
        {"gui_scale", formatFloat(settings.guiScale)},
        {"fullscreen", settings.fullscreen ? "1" : "0"},
    };
    for (size_t i = 0; i < kActionCount; ++i) {
        const auto action = static_cast<Action>(i);
        kv.emplace_back(actionSettingsKey(action), nu::inputBindingId(settings.controls[action]));
    }
    const std::string text = "# Nine Under settings (written by the game)\n" + nu::formatKeyValues(kv);
    const auto path = settingsPath();
    if (!nu::writeBinaryFile(path, text.data(), text.size())) {
        NU_LOG_WARN("Could not save settings to {}", path.string());
    }
}

} // namespace nine
