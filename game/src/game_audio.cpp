// Game audio glue: sound bank lookup, ambience / music beds, world loops, listener, footsteps.
#include "game_app.hpp"

#include "nu/core/paths.hpp"

#include <algorithm>

namespace nine {
namespace {

constexpr float kStepStride = 2.1f;    // metres between footsteps on ash
constexpr float kStepStrideInk = 1.5f; // shorter, dragging steps in ink
constexpr float kMusicFade = 2.0f;

} // namespace

std::filesystem::path GameApp::audioRoot() const {
#if defined(NU_GAME_EDIT_SOURCE_ASSETS) && NU_GAME_EDIT_SOURCE_ASSETS
    // Dev builds read sounds straight from the source tree, so new files work without a rebuild.
    const std::filesystem::path source = std::filesystem::path(NU_GAME_ASSET_SOURCE_DIR) / "audio";
    if (std::filesystem::exists(source)) {
        return source;
    }
#endif
    return nu::Paths::resolveData("audio");
}

void GameApp::applyVolumes() {
    audio().setMasterVolume(settings_.masterVolume);
    audio().setBusVolume(nu::AudioBus::Sfx, settings_.sfxVolume);
    audio().setBusVolume(nu::AudioBus::Ui, settings_.sfxVolume);
    audio().setBusVolume(nu::AudioBus::Ambience, settings_.ambienceVolume);
    audio().setBusVolume(nu::AudioBus::Music, settings_.musicVolume);
}

void GameApp::rescanSounds() {
    sounds_.scan(audio(), audioRoot());
}

void GameApp::restartWorldLoops() {
    for (WorldLoop& loop : worldLoops_) {
        audio().stopLoop(loop.handle, 0.5f);
    }
    worldLoops_.clear();
    for (size_t i = 0; i < arenaMap_.objects.size(); ++i) {
        const MapObject& obj = arenaMap_.objects[i];
        nu::SoundHandle handle = 0;
        if (obj.kind == MapObjectKind::Brazier) {
            const nu::Vec3 at = brazierFirePosition(propPose(i).at);
            handle = sounds_.startLoop(Loop::Brazier, 2.0f, &at);
        } else if (obj.kind == MapObjectKind::InkPool) {
            const nu::Vec3 at = obj.position + nu::Vec3{0.0f, 0.2f, 0.0f};
            handle = sounds_.startLoop(Loop::InkPool, 2.0f, &at);
        }
        if (handle != 0) {
            worldLoops_.push_back({handle, i});
        }
    }
    const nu::Vec3 fall{0.0f, 2.0f, arena_.island.fallZ};
    if (const nu::SoundHandle handle = sounds_.startLoop(Loop::InkFall, 2.0f, &fall)) {
        worldLoops_.push_back({handle, kNoObject});
    }
}

void GameApp::updateAudio(float) {
    audio().setListener(camera().position(), camera().forward());

    if (ambienceLoop_ == 0 && sounds_.has(Loop::ArenaAmbience)) {
        ambienceLoop_ = sounds_.startLoop(Loop::ArenaAmbience, 3.0f);
    }

    // Music follows the screen: menu theme outside a run, arena theme inside it, none in the editor.
    const bool inRun = screen_ == AppScreen::Playing || screen_ == AppScreen::Paused ||
                       screen_ == AppScreen::Death ||
                       (screen_ == AppScreen::Settings && settingsReturn_ == AppScreen::Paused);
    // The intro has no music: water, wind and his breathing, then the arena theme with control.
    const bool silent = screen_ == AppScreen::MapEditor || screen_ == AppScreen::Intro;
    const Loop wanted = silent ? Loop::Count : (inRun ? Loop::ArenaMusic : Loop::MenuMusic);
    if (wanted != musicPlaying_) {
        audio().stopLoop(musicLoop_, kMusicFade);
        musicLoop_ = wanted != Loop::Count ? sounds_.startLoop(wanted, kMusicFade) : 0;
        musicPlaying_ = wanted;
    }

    const bool ultOn = ultActive() && (screen_ == AppScreen::Playing || screen_ == AppScreen::Paused);
    if (ultOn && ultLoop_ == 0) {
        ultLoop_ = sounds_.startLoop(Loop::UltBurn, 0.3f);
    } else if (!ultOn && ultLoop_ != 0) {
        audio().stopLoop(ultLoop_, 0.6f);
    }
}

void GameApp::updateFootsteps() {
    const nu::Vec3 pos = character().position();
    const nu::Vec3 last = lastStepPos_;
    lastStepPos_ = pos;
    if (screen_ != AppScreen::Playing || !isSimulating() || !character().onGround()) {
        return;
    }
    const float moved = glm::length(nu::Vec2{pos.x - last.x, pos.z - last.z});
    if (moved > 1.0f) {
        return; // respawn, not a step
    }
    if (dashActive()) {
        static_cast<void>(playerAnim_.consumeFootfall()); // the dash's own sound covers its strides
        return;
    }
    const bool inInk = playerInInkPool();
    if (playerAnim_.ready()) {
        // Steps land when his feet do (foot plants of the run clip): sound, ash, a slight dip.
        if (playerAnim_.consumeFootfall()) {
            sounds_.play(inInk ? Sfx::StepInk : Sfx::Step);
            if (!inInk) {
                motes_.puffAsh(playerAnim_.footfallPosition(), tuning_.feel.footfallAsh);
                if (fury_ > 0.5f) { // the ultimate: he burns his footprints into the ground
                    abilityFx_.scorch(groundUnder(playerAnim_.footfallPosition()), 0.24f, 1.3f);
                }
            }
            const float kick = tuning_.feel.footfallKick;
            camera().pitch = std::clamp(camera().pitch - kick, -89.0f, 89.0f);
            cameraKickPitch_ += kick;
        }
        return;
    }
    stepDistance_ += moved;
    if (stepDistance_ >= (inInk ? kStepStrideInk : kStepStride)) {
        stepDistance_ = 0.0f;
        sounds_.play(inInk ? Sfx::StepInk : Sfx::Step);
    }
}

} // namespace nine
