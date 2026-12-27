#include "sound_bank.hpp"

#include "nu/core/log.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <map>

namespace nine {
namespace {

struct SfxDef {
    const char* stem;
    float volume;
    float pitchMin;
    float pitchMax;
    nu::AudioBus bus;
    float minDistance; ///< spatial falloff (used by playAt)
    float maxDistance;
    const char* fallbackStem; ///< placeholder used until the event has its own files
    float fallbackPitch;
};

constexpr nu::AudioBus kSfx = nu::AudioBus::Sfx;
constexpr nu::AudioBus kUi = nu::AudioBus::Ui;

// Order must match `Sfx`. Files: audio/sfx/<stem>[_NN].{ogg,wav,flac,mp3}
constexpr std::array<SfxDef, static_cast<size_t>(Sfx::Count)> kSfxDefs{{
    {"fireball_cast", 0.70f, 0.94f, 1.06f, kSfx, 4.0f, 40.0f, nullptr, 1.0f},
    {"fireball_hit", 1.00f, 0.94f, 1.06f, kSfx, 5.0f, 45.0f, nullptr, 1.0f},
    {"slash_swing", 0.80f, 0.93f, 1.07f, kSfx, 4.0f, 40.0f, nullptr, 1.0f},
    {"slash_hit", 0.90f, 0.95f, 1.05f, kSfx, 5.0f, 40.0f, "fireball_hit", 0.82f},
    {"ability_lava_wave", 0.95f, 0.95f, 1.05f, kSfx, 6.0f, 50.0f, "slash_swing", 0.7f},
    {"dash", 0.80f, 0.95f, 1.05f, kSfx, 4.0f, 40.0f, nullptr, 1.0f},
    {"barrier_up", 0.80f, 0.97f, 1.03f, kSfx, 4.0f, 40.0f, nullptr, 1.0f},
    {"barrier_hit", 0.70f, 0.90f, 1.10f, kSfx, 4.0f, 40.0f, nullptr, 1.0f},
    {"barrier_break", 0.90f, 0.95f, 1.05f, kSfx, 4.0f, 40.0f, nullptr, 1.0f},
    {"barrier_nova", 1.00f, 0.95f, 1.05f, kSfx, 6.0f, 50.0f, "fireball_hit", 0.78f},
    {"ult_start", 1.00f, 0.98f, 1.02f, kSfx, 6.0f, 50.0f, nullptr, 1.0f},
    {"reload", 0.60f, 0.95f, 1.05f, kSfx, 4.0f, 30.0f, nullptr, 1.0f},
    {"reload_fast", 0.60f, 0.97f, 1.03f, kSfx, 4.0f, 30.0f, "reload", 2.2f},
    {"reload_impact", 0.85f, 0.96f, 1.04f, kSfx, 4.0f, 30.0f, nullptr, 1.0f},
    {"reload_clash", 0.85f, 0.95f, 1.05f, kSfx, 4.0f, 30.0f, "reload_impact", 1.35f},
    {"reload_done", 0.50f, 0.97f, 1.03f, kSfx, 4.0f, 30.0f, nullptr, 1.0f},
    {"empty_click", 0.50f, 0.95f, 1.05f, kSfx, 4.0f, 30.0f, nullptr, 1.0f},
    {"step_heavy", 0.16f, 0.92f, 1.06f, kSfx, 3.0f, 25.0f, "step_ash", 0.85f}, // v0.13: his weight
    {"step_ink", 0.45f, 0.88f, 1.12f, kSfx, 3.0f, 25.0f, "step_ash", 0.8f},
    {"player_hurt", 0.80f, 0.95f, 1.05f, kSfx, 4.0f, 40.0f, nullptr, 1.0f},
    {"player_death", 1.00f, 1.00f, 1.00f, kSfx, 4.0f, 40.0f, nullptr, 1.0f},
    {"finisher_grab", 0.85f, 0.95f, 1.05f, kSfx, 4.0f, 40.0f, "slash_hit", 1.25f},
    {"finisher_blow", 1.00f, 0.96f, 1.04f, kSfx, 5.0f, 45.0f, "slash_hit", 0.75f},
    {"finisher_slam", 1.00f, 0.95f, 1.05f, kSfx, 5.0f, 45.0f, "reload_impact", 0.8f},
    {"finisher_heal", 0.75f, 0.98f, 1.02f, kSfx, 4.0f, 40.0f, "barrier_up", 0.8f},
    {"imp_windup", 0.80f, 0.90f, 1.15f, kSfx, 4.0f, 40.0f, nullptr, 1.0f},
    {"imp_spit", 0.70f, 0.90f, 1.10f, kSfx, 4.0f, 40.0f, nullptr, 1.0f},
    {"imp_death", 0.90f, 0.88f, 1.12f, kSfx, 5.0f, 45.0f, nullptr, 1.0f},
    {"hellhound_growl", 0.85f, 0.92f, 1.08f, kSfx, 4.0f, 40.0f, "imp_windup", 0.55f},
    {"hellhound_lunge", 0.90f, 0.94f, 1.06f, kSfx, 4.0f, 40.0f, "slash_swing", 1.2f},
    {"hellhound_death", 0.90f, 0.92f, 1.08f, kSfx, 5.0f, 45.0f, "imp_death", 0.6f},
    {"brute_windup", 0.95f, 0.93f, 1.07f, kSfx, 5.0f, 45.0f, "hellhound_growl", 0.62f},
    {"brute_swing", 0.95f, 0.94f, 1.06f, kSfx, 5.0f, 45.0f, "slash_swing", 0.6f},
    {"brute_slam", 1.00f, 0.95f, 1.05f, kSfx, 7.0f, 55.0f, "finisher_slam", 0.75f},
    {"brute_death", 1.00f, 0.94f, 1.06f, kSfx, 6.0f, 50.0f, "hellhound_death", 0.62f},
    {"nest_wake", 1.00f, 0.95f, 1.05f, kSfx, 7.0f, 55.0f, "husk_hatch", 0.6f},
    {"nest_hit", 0.70f, 0.90f, 1.10f, kSfx, 5.0f, 45.0f, "ink_splat", 0.8f},
    {"nest_burst", 1.00f, 0.96f, 1.04f, kSfx, 8.0f, 60.0f, "husk_hatch", 0.5f},
    {"swarmer_emerge", 0.55f, 0.88f, 1.15f, kSfx, 4.0f, 35.0f, "ink_splat", 1.3f},
    {"swarmer_rear", 0.80f, 0.94f, 1.08f, kSfx, 4.0f, 32.0f, "imp_windup", 1.6f},
    {"swarmer_dart", 0.65f, 0.90f, 1.12f, kSfx, 4.0f, 32.0f, "slash_swing", 1.6f},
    {"swarmer_bite", 0.85f, 0.92f, 1.10f, kSfx, 4.0f, 35.0f, "impact_bone", 1.5f},
    {"swarmer_death", 0.85f, 0.88f, 1.14f, kSfx, 5.0f, 45.0f, "impact_bone", 1.2f},
    {"swarmer_land", 0.60f, 0.90f, 1.12f, kSfx, 4.0f, 30.0f, "impact_bone", 0.8f},
    {"snare_draw", 0.90f, 0.95f, 1.05f, kSfx, 6.0f, 50.0f, "impact_iron", 1.1f},
    {"snare_whirl", 0.95f, 0.97f, 1.03f, kSfx, 8.0f, 60.0f, "slash_swing", 0.7f},
    {"snare_catch", 1.00f, 0.97f, 1.03f, kSfx, 5.0f, 45.0f, "break_iron", 1.2f},
    {"snare_strain", 0.80f, 0.94f, 1.06f, kSfx, 5.0f, 45.0f, "impact_iron", 0.8f},
    {"snare_break", 1.00f, 0.97f, 1.03f, kSfx, 5.0f, 45.0f, "break_iron", 1.0f},
    {"snare_fall", 0.90f, 0.94f, 1.06f, kSfx, 6.0f, 50.0f, "break_iron", 1.1f},
    {"sludge_windup", 0.90f, 0.92f, 1.08f, kSfx, 6.0f, 50.0f, "imp_windup", 0.52f},
    {"sludge_strike", 1.00f, 0.94f, 1.06f, kSfx, 6.0f, 50.0f, "slash_swing", 0.78f},
    {"sludge_hit", 0.95f, 0.92f, 1.08f, kSfx, 5.0f, 45.0f, "slash_hit", 0.62f},
    {"sludge_let_go", 1.00f, 0.95f, 1.05f, kSfx, 7.0f, 55.0f, "imp_death", 0.7f},
    {"sludge_slam", 1.00f, 0.95f, 1.05f, kSfx, 7.0f, 55.0f, "finisher_slam", 0.68f},
    {"sludge_drip", 0.30f, 0.85f, 1.20f, kSfx, 2.5f, 22.0f, "step_ink", 1.5f},
    {"sludge_death", 1.00f, 0.93f, 1.07f, kSfx, 6.0f, 50.0f, "imp_death", 0.45f},
    {"husk_hatch", 0.90f, 0.95f, 1.05f, kSfx, 5.0f, 45.0f, "imp_windup", 0.77f},
    {"wave_stir", 1.00f, 1.00f, 1.00f, kSfx, 4.0f, 40.0f, "imp_windup", 0.55f},
    {"gate_open", 1.00f, 1.00f, 1.00f, kSfx, 4.0f, 40.0f, "fireball_hit", 0.45f},
    {"impact_stone", 0.80f, 0.92f, 1.08f, kSfx, 4.0f, 40.0f, "fireball_hit", 0.7f},
    {"impact_wood", 0.80f, 0.92f, 1.08f, kSfx, 4.0f, 40.0f, "impact_stone", 0.85f},
    {"impact_iron", 0.70f, 0.92f, 1.08f, kSfx, 4.0f, 40.0f, "impact_stone", 1.2f},
    {"impact_bone", 0.75f, 0.92f, 1.08f, kSfx, 4.0f, 35.0f, "impact_stone", 1.3f},
    {"ink_splat", 0.75f, 0.90f, 1.10f, kSfx, 4.0f, 35.0f, "step_ink", 0.8f},
    {"ink_quench", 0.80f, 0.92f, 1.08f, kSfx, 4.0f, 38.0f, "reload_done", 0.7f},
    {"ink_pull", 0.70f, 0.90f, 1.10f, kSfx, 4.0f, 30.0f, "step_ink", 0.8f},
    {"land_heavy", 0.90f, 0.94f, 1.06f, kSfx, 5.0f, 40.0f, "reload_impact", 0.9f},
    {"impact_clay", 0.80f, 0.92f, 1.08f, kSfx, 4.0f, 40.0f, "impact_stone", 1.3f},
    {"break_clay", 0.95f, 0.93f, 1.07f, kSfx, 5.0f, 45.0f, "impact_clay", 0.85f},
    {"break_stone", 0.95f, 0.93f, 1.07f, kSfx, 5.0f, 45.0f, "impact_stone", 0.75f},
    {"break_iron", 0.85f, 0.95f, 1.05f, kSfx, 5.0f, 50.0f, "impact_iron", 0.75f},
    {"break_bone", 0.90f, 0.93f, 1.07f, kSfx, 5.0f, 40.0f, "impact_bone", 0.85f},
    {"ui_hover", 0.60f, 0.94f, 1.06f, kUi, 4.0f, 40.0f, nullptr, 1.0f},
    {"ui_confirm", 0.80f, 0.97f, 1.03f, kUi, 4.0f, 40.0f, nullptr, 1.0f},
    {"ui_back", 0.75f, 0.97f, 1.03f, kUi, 4.0f, 40.0f, "ui_confirm", 0.8f},
    {"skill_unlock", 0.80f, 1.00f, 1.00f, kUi, 4.0f, 40.0f, nullptr, 1.0f},
    {"level_up", 0.90f, 1.00f, 1.00f, kUi, 4.0f, 40.0f, "skill_unlock", 0.75f},
}};

struct LoopDef {
    const char* folder;
    const char* stem;
    float volume;
    nu::AudioBus bus;
    float minDistance;
    float maxDistance;
    bool startsInPlay; ///< Kept in memory, so starting it costs no frame time; the long beds stream.
};

// Order must match `Loop`. Files: audio/<folder>/<stem>[_NN].{ogg,wav,flac,mp3}
constexpr std::array<LoopDef, static_cast<size_t>(Loop::Count)> kLoopDefs{{
    {"amb", "amb_arena", 0.60f, nu::AudioBus::Ambience, 0.0f, 0.0f, false},
    {"amb", "loop_brazier", 0.55f, nu::AudioBus::Ambience, 1.5f, 12.0f, true},
    {"amb", "loop_ink_pool", 0.50f, nu::AudioBus::Ambience, 1.5f, 10.0f, true},
    {"amb", "loop_ink_fall", 0.90f, nu::AudioBus::Ambience, 6.0f, 38.0f, true},
    {"amb", "loop_vale", 0.85f, nu::AudioBus::Ambience, 0.0f, 0.0f, true},
    {"amb", "vale_fade", 0.90f, nu::AudioBus::Sfx, 0.0f, 0.0f, true},
    {"sfx", "loop_ult", 0.60f, nu::AudioBus::Sfx, 0.0f, 0.0f, true},
    {"sfx", "loop_swarm", 0.80f, nu::AudioBus::Sfx, 5.0f, 40.0f, true},
    {"music", "music_menu", 0.70f, nu::AudioBus::Music, 0.0f, 0.0f, false},
    {"music", "music_arena", 0.50f, nu::AudioBus::Music, 0.0f, 0.0f, false},
}};

bool isAudioFile(const std::filesystem::path& p) {
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext == ".ogg" || ext == ".wav" || ext == ".flac" || ext == ".mp3";
}

/// `stem` itself or `stem_<digits>`.
bool matchesStem(const std::string& name, const std::string& stem) {
    if (name == stem) {
        return true;
    }
    if (name.size() <= stem.size() + 1 || name.compare(0, stem.size(), stem) != 0 || name[stem.size()] != '_') {
        return false;
    }
    return std::all_of(name.begin() + static_cast<long>(stem.size()) + 1, name.end(),
                       [](unsigned char c) { return std::isdigit(c) != 0; });
}

std::vector<std::filesystem::path> listAudio(const std::filesystem::path& dir) {
    std::vector<std::filesystem::path> out;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (entry.is_regular_file(ec) && isAudioFile(entry.path())) {
            out.push_back(entry.path());
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::filesystem::path> filesFor(const std::vector<std::filesystem::path>& all, const char* stem) {
    std::vector<std::filesystem::path> out;
    for (const auto& p : all) {
        if (matchesStem(p.stem().string(), stem)) {
            out.push_back(p);
        }
    }
    return out;
}

} // namespace

void SoundBank::scan(nu::AudioEngine& audio, const std::filesystem::path& audioRoot) {
    audio_ = &audio;
    const auto sfxAll = listAudio(audioRoot / "sfx");
    for (size_t i = 0; i < kSfxDefs.size(); ++i) {
        const SfxDef& def = kSfxDefs[i];
        sfxFiles_[i] = filesFor(sfxAll, def.stem);
        sfxIsFallback_[i] = false;
        if (sfxFiles_[i].empty() && def.fallbackStem != nullptr) {
            sfxFiles_[i] = filesFor(sfxAll, def.fallbackStem);
            sfxIsFallback_[i] = !sfxFiles_[i].empty();
        }
        lastVariant_[i] = -1;
        for (const auto& p : sfxFiles_[i]) {
            audio.preload(p);
        }
    }
    std::map<std::string, std::vector<std::filesystem::path>> folders;
    for (size_t i = 0; i < kLoopDefs.size(); ++i) {
        const LoopDef& def = kLoopDefs[i];
        auto it = folders.find(def.folder);
        if (it == folders.end()) {
            it = folders.emplace(def.folder, listAudio(audioRoot / def.folder)).first;
        }
        loopFiles_[i] = filesFor(it->second, def.stem);
        if (def.startsInPlay) {
            for (const auto& p : loopFiles_[i]) {
                audio.preload(p);
            }
        }
    }
    NU_LOG_INFO("Sound bank: {}", summary());
}

void SoundBank::setLoopVolume(Loop loop, nu::SoundHandle handle, float scale) {
    if (audio_ != nullptr && handle != 0) {
        audio_->setLoopVolume(handle, kLoopDefs[static_cast<size_t>(loop)].volume * scale);
    }
}

bool SoundBank::has(Sfx sfx) const {
    const auto i = static_cast<size_t>(sfx);
    return i < sfxFiles_.size() && !sfxFiles_[i].empty() && !sfxIsFallback_[i];
}

bool SoundBank::has(Loop loop) const {
    const auto i = static_cast<size_t>(loop);
    return i < loopFiles_.size() && !loopFiles_[i].empty();
}

std::string SoundBank::summary() const {
    int sfx = 0;
    for (size_t i = 0; i < sfxFiles_.size(); ++i) {
        sfx += has(static_cast<Sfx>(i)) ? 1 : 0;
    }
    int loops = 0;
    for (size_t i = 0; i < loopFiles_.size(); ++i) {
        loops += has(static_cast<Loop>(i)) ? 1 : 0;
    }
    char buf[96];
    std::snprintf(buf, sizeof(buf), "%d/%d sound events, %d/%d loops have their own files", sfx,
                  static_cast<int>(Sfx::Count), loops, static_cast<int>(Loop::Count));
    return buf;
}

void SoundBank::play(Sfx sfx, float volumeScale) {
    playImpl(sfx, false, nu::Vec3{0.0f}, volumeScale);
}

void SoundBank::playAt(Sfx sfx, const nu::Vec3& position, float volumeScale) {
    playImpl(sfx, true, position, volumeScale);
}

void SoundBank::playImpl(Sfx sfx, bool spatial, const nu::Vec3& position, float volumeScale) {
    const auto i = static_cast<size_t>(sfx);
    if (audio_ == nullptr || i >= sfxFiles_.size() || sfxFiles_[i].empty()) {
        return;
    }
    const auto& files = sfxFiles_[i];
    int pick = 0;
    if (files.size() > 1) {
        // Never the same variant twice in a row.
        const int last = lastVariant_[i];
        const int count = static_cast<int>(files.size());
        pick = std::uniform_int_distribution<int>(0, last >= 0 ? count - 2 : count - 1)(rng_);
        if (last >= 0 && pick >= last) {
            ++pick;
        }
    }
    lastVariant_[i] = pick;

    const SfxDef& def = kSfxDefs[i];
    nu::SoundParams params;
    params.bus = def.bus;
    params.volume = def.volume * volumeScale;
    params.pitch = std::uniform_real_distribution<float>(def.pitchMin, def.pitchMax)(rng_);
    if (sfxIsFallback_[i]) {
        params.pitch *= def.fallbackPitch;
    }
    params.spatial = spatial;
    params.position = position;
    params.minDistance = def.minDistance;
    params.maxDistance = def.maxDistance;
    audio_->playSound(files[static_cast<size_t>(pick)], params);
}

nu::SoundHandle SoundBank::startLoop(Loop loop, float fadeInSeconds, const nu::Vec3* position) {
    const auto i = static_cast<size_t>(loop);
    if (audio_ == nullptr || i >= loopFiles_.size() || loopFiles_[i].empty()) {
        return 0;
    }
    const LoopDef& def = kLoopDefs[i];
    const auto& files = loopFiles_[i];
    std::uniform_int_distribution<size_t> pickDist(0, files.size() - 1);
    nu::SoundParams params;
    params.bus = def.bus;
    params.volume = def.volume;
    if (position != nullptr) {
        // World loops: detune and offset each copy so a row of braziers does not phase.
        params.spatial = true;
        params.position = *position;
        params.minDistance = def.minDistance;
        params.maxDistance = def.maxDistance;
        params.pitch = std::uniform_real_distribution<float>(0.92f, 1.08f)(rng_);
        params.startAtSeconds = std::uniform_real_distribution<float>(0.0f, 20.0f)(rng_);
    }
    return audio_->playLoop(files[pickDist(rng_)], params, fadeInSeconds);
}

} // namespace nine
