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
    const nu::Vec3 fall = inComb() ? Comb::stormAt() : nu::Vec3{0.0f, 2.0f, arena_.island.fallZ}; // the storm roars as the ink fall does
    if (const nu::SoundHandle handle = sounds_.startLoop(Loop::InkFall, 2.0f, &fall)) {
        worldLoops_.push_back({handle, kNoObject});
    }
}

void GameApp::updateAudio(float) {
    const nu::Camera& ears = screen_ == AppScreen::Cutscene ? viewCamera_ : camera();
    audio().setListener(ears.position(), ears.forward());

    if (ambienceLoop_ == 0 && sounds_.has(Loop::ArenaAmbience)) {
        ambienceLoop_ = sounds_.startLoop(Loop::ArenaAmbience, 3.0f);
    }

    // Music follows the screen: menu theme outside a run, arena theme inside it, none in the editor.
    const bool inRun = screen_ == AppScreen::Playing || screen_ == AppScreen::Paused ||
                       screen_ == AppScreen::Death || screen_ == AppScreen::Cutscene ||
                       (screen_ == AppScreen::Settings && settingsReturn_ == AppScreen::Paused);
    // The intro has no music: water, wind and his breathing, then the arena theme with control.
    // Nor is there any from the vale on.
    const bool silent = screen_ == AppScreen::MapEditor || screen_ == AppScreen::Intro ||
                        (inRun && !inComb() && (encounter_.valeLeft < 1.0f || (screen_ == AppScreen::Cutscene && cutscene_.kind == CutsceneKind::Vale)));
    const Loop wanted = silent ? Loop::Count : (inRun ? Loop::ArenaMusic : Loop::MenuMusic);
    if (wanted != musicPlaying_) {
        audio().stopLoop(musicLoop_, kMusicFade);
        musicLoop_ = wanted != Loop::Count ? sounds_.startLoop(wanted, kMusicFade) : 0;
        musicPlaying_ = wanted;
    }

    const bool ultOn = ultActive() && (screen_ == AppScreen::Playing || screen_ == AppScreen::Paused || screen_ == AppScreen::Cutscene);
    if (ultOn && ultLoop_ == 0) {
        ultLoop_ = sounds_.startLoop(Loop::UltBurn, 0.3f);
    } else if (!ultOn && ultLoop_ != 0) {
        audio().stopLoop(ultLoop_, 0.6f);
    }
    updateSwarmSound();
    updateValeAudio();
}

void GameApp::updateValeAudio() {
    const bool scene = screen_ == AppScreen::Cutscene && cutscene_.skipped < 0.0f;
    const bool inVale = scene && cutscene_.kind == CutsceneKind::Vale;
    const float left = encounter_.valeLeft;
    // How much of it he hears: some of it as the gate goes down, all of it out there, less as it goes.
    float heard = 0.0f;
    if (inVale) {
        heard = std::min(cutscene_.time / 1.5f, 1.0f) * left * left;
    } else if (scene) {
        const float end = gateSceneLength(tuning_.encounter.gateOpenSeconds);
        heard = 0.6f * encounter_.gateOpen * std::clamp((end - cutscene_.time) / 0.6f, 0.0f, 1.0f);
    }
    if (heard > 0.0f && valeLoop_ == 0) {
        valeLoop_ = sounds_.startLoop(Loop::Vale, 0.0f);
    } else if (heard <= 0.0f && valeLoop_ != 0) {
        audio().stopLoop(valeLoop_, 0.4f);
    }
    sounds_.setLoopVolume(Loop::Vale, valeLoop_, heard);
    sounds_.setLoopVolume(Loop::ArenaAmbience, ambienceLoop_, 1.0f - (inVale ? 0.9f : 0.6f) * heard);
    for (const WorldLoop& loop : worldLoops_) {
        if (loop.object == kNoObject) { // the ink fall is not there until the vale is not
            sounds_.setLoopVolume(Loop::InkFall, loop.handle, 1.0f - left);
        }
    }
    const bool going = inVale && cutscene_.time >= kValeTruthCut;
    if (going && valeFade_ == 0) {
        valeFade_ = sounds_.startLoop(Loop::ValeFade, 0.0f);
    } else if (!going && valeFade_ != 0) {
        audio().stopLoop(valeFade_, scene ? 0.0f : 0.4f);
    }
}

void GameApp::updateFootsteps() {
    const nu::Vec3 pos = character().position();
    const nu::Vec3 last = lastStepPos_;
    lastStepPos_ = pos;
    const bool scene = screen_ == AppScreen::Cutscene;
    if ((!scene && !isSimulating()) || !character().onGround()) {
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
    const bool inInk = footing_.inInk() > 0.4f;
    if (playerAnim_.consumePull()) {
        sounds_.play(Sfx::InkPull, 0.6f + 0.4f * footing_.sunk());
        cameraFeel_.kick(tuning_.feel.footfallKick * 0.7f);
    }
    if (playerAnim_.ready()) {
        // Steps land when his feet do (foot plants of the run clip): sound, ash, a slight dip.
        if (playerAnim_.consumeFootfall()) {
            const bool grass = scene && valeLeft() > 0.8f; // no stone under him there, and no ash
            sounds_.play(inInk ? Sfx::StepInk : Sfx::Step, grass ? 0.3f : 1.0f);
            if (const auto sheet = inInk ? inkPoolAt(playerFeet()) : std::nullopt) {
                inkFx_.step(playerAnim_.footfallPosition(), 0.5f + 0.5f * footing_.sunk(), *sheet);
            } else if (footing_.wet() > 0.08f) {
                inkFx_.print(groundUnder(playerAnim_.footfallPosition()), footing_.wet());
            }
            if (!inInk && !grass) {
                motes_.puffAsh(playerAnim_.footfallPosition(), tuning_.feel.footfallAsh);
                if (fury_ > 0.5f) { // the ultimate: he burns his footprints into the ground
                    abilityFx_.scorch(groundUnder(playerAnim_.footfallPosition()), 0.24f, 1.3f);
                }
            }
            cameraFeel_.kick(scene ? 0.0f : tuning_.feel.footfallKick);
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
