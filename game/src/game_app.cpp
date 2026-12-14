#include "game_app.hpp"

#include "game_constants.hpp"
#include "game_math.hpp"

#include "arena_dressing.hpp"

#include "arena_greybox.hpp"
#include "procgen.hpp"
#include "props.hpp"
#include "ui/menus.hpp"
#include "ui/theme.hpp"

#include "nu/assets/texture_loader.hpp"
#include "nu/core/log.hpp"
#include "nu/core/paths.hpp"

#include <imgui.h>
#include <imgui_impl_vulkan.h>
#include <imgui_internal.h> // ImGui::GetHoveredID (menu hover sound)

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <iterator>
#include <limits>
#include <optional>

namespace nine {

GameApp::GameApp() : nu::Application(nu::ApplicationDesc{"Nine Under", 1600, 900, false}) {}

void GameApp::configureCharacter(nu::CharacterDesc& desc) {
    desc.radius = kPlayerCapsuleRadius;
    desc.halfHeight = kPlayerCapsuleHalfHeight;
}

void GameApp::onInit() {
    NU_GAME_INFO("Game init - Arena I (The Grey Threshold) v{}.{}.{}", NU_VERSION_MAJOR, NU_VERSION_MINOR,
                 NU_VERSION_PATCH);
    loadTuningFile(false);
    arenaMap_ = makeDefaultArenaMap();
    const auto mapPath = arenaMapPath();
    if (std::filesystem::exists(mapPath)) {
        loadArenaMap(mapPath, arenaMap_);
    } else {
        saveArenaMap(mapPath, arenaMap_);
    }
    buildArenaOne();
    tryLoadUrns();
    loadEnvModels();
    playerAnim_.load(renderer(), nu::Paths::resolveData("models/character/chr_scoriath.glb"));
    setupHotReload();
    motes_.init({-29.0f, 0.0f, -26.0f}, {29.0f, 10.0f, 34.0f}, 200);
    loadAbilityIcons();
    camera().setFovY(kCameraFov);
    camera().setDistance(kCameraDistance);
    camera().setPivot(kPlayerShoulderAboveCenter + 0.25f, kCameraShoulder, 0.15f);
    loadSettings(settings_);
    ui::initTheme(imgui(), gui());
    applySettings();
    rescanSounds();
    restartWorldLoops();
    resetEncounter();
    enterMainMenu();

    // Dev/automation: `--start <state>` skips the main menu (used for screenshots).
    if (const auto start = argValue("--start")) {
        if (*start == "play") {
            startPlay();
        } else if (*start == "intro") {
            startIntro();
        } else if (*start == "editor") {
            enterMapEditor();
        } else if (*start == "settings") {
            openSettings(AppScreen::MainMenu);
        } else if (*start == "controls") {
            openSettings(AppScreen::MainMenu);
            settingsTab_ = SettingsTab::Controls;
        } else if (*start == "credits") {
            openSettings(AppScreen::MainMenu);
            settingsTab_ = SettingsTab::Credits;
        } else if (*start == "pause") {
            startPlay();
            pauseGame();
        } else if (*start == "death") {
            startPlay();
            killPlayer();
        } else if (*start == "skills") {
            startPlay();
            toggleSkillTree();
        } else if (*start == "cleared") {
            startPlay();
            devClearArena();
        }
    }
}

void GameApp::onShutdown() {
    audio().stopAllLoops();
    destroyAbilityIcons();
    playerAnim_.destroy(renderer());
    if (urnProp_) {
        urnProp_->destroy(renderer());
        urnProp_.reset();
    }
    for (std::optional<nu::ModelAsset>& model : envModels_) {
        if (model) {
            model->destroy(renderer());
            model.reset();
        }
    }
    if (!meshesReady_) {
        return;
    }
    arenaMeshes_.destroy(renderer().meshes());
    renderer().meshes().destroy(flutedMesh_);
    renderer().meshes().destroy(cubeMesh_);
    renderer().meshes().destroy(cylinderMesh_);
    renderer().meshes().destroy(taperMesh_);
    renderer().meshes().destroy(bowlMesh_);
    renderer().meshes().destroy(playerMesh_);
    renderer().meshes().destroy(impMesh_);
    renderer().meshes().destroy(projectileMesh_);
    meshesReady_ = false;
}

std::filesystem::path GameApp::arenaMapPath() const {
#if defined(NU_GAME_EDIT_SOURCE_ASSETS) && NU_GAME_EDIT_SOURCE_ASSETS
    // Dev builds: the staged data/ folder is overwritten on every build, so the
    // map editor must save to the source assets/ tree.
    const std::filesystem::path sourceMapDir = std::filesystem::path(NU_GAME_ASSET_SOURCE_DIR) / "maps";
    if (std::filesystem::exists(sourceMapDir)) {
        return sourceMapDir / "arena_i.json";
    }
#endif
    return nu::Paths::resolveData("maps/arena_i.json");
}

void GameApp::buildArenaOne() {
    auto& factory = renderer().meshes();
    cubeMesh_ = factory.createCube(1.0f);
    cylinderMesh_ = factory.createCylinder(0.5f, 0.5f, 1.0f, 16);
    taperMesh_ = factory.createCylinder(0.5f, 0.2f, 1.0f, 12);
    bowlMesh_ = factory.createCylinder(0.25f, 0.5f, 1.0f, 14);
    flutedMesh_ = createFlutedColumn(factory);
    playerMesh_ = factory.createCapsule(0.4f, 0.5f, 10);
    impMesh_ = factory.createCapsule(0.35f, 0.45f, 10);
    projectileMesh_ = factory.createCube(1.0f);
    meshesReady_ = true;

    arena_ = buildArenaOneGreybox(factory, physics(), arenaMeshes_, sceneryMeshes(),
                                  nu::Vec2{arenaMap_.spawnPoint.x, arenaMap_.spawnPoint.z});
    rebuildMapCollisions();
    NU_GAME_INFO("Arena I ready ({} static draw items)", arena_.draws.size());
}

void GameApp::rebuildMapCollisions() {
    // Rebuilt on play entry and when leaving the editor so colliders match what is drawn.
    for (nu::PhysicsBodyId& id : mapBodies_) {
        physics().removeBody(id);
    }
    mapBodies_.clear();
    obstacles_.clear();
    std::vector<PropCollider> colliders;
    for (const MapObject& obj : arenaMap_.objects) {
        appendPropColliders(obj, colliders);
    }
    for (const PropCollider& c : colliders) {
        mapBodies_.push_back(physics().addBox(c.halfExtents, c.center, procgen::yawQuat(c.yaw), true));
        obstacles_.push_back({{c.center.x, c.center.z}, std::max(c.halfExtents.x, c.halfExtents.z) * 0.95f});
    }
}

SceneryMeshes GameApp::sceneryMeshes() const {
    SceneryMeshes m;
    m.cube = &cubeMesh_;
    m.cylinder = &cylinderMesh_;
    m.taper = &taperMesh_;
    m.fluted = &flutedMesh_;
    m.bowl = &bowlMesh_;
    m.capsule = &impMesh_;
    for (size_t k = 0; k < envModels_.size(); ++k) {
        if (envModels_[k]) {
            m.overrides[k] = &*envModels_[k];
        }
    }
    const size_t urn = static_cast<size_t>(MapObjectKind::Urn);
    if (!m.overrides[urn] && urnProp_) {
        m.overrides[urn] = &*urnProp_;
    }
    return m;
}

void GameApp::loadEnvModels() {
    for (size_t k = 0; k < envModels_.size(); ++k) {
        const auto kind = static_cast<MapObjectKind>(k);
        if (envModels_[k]) {
            envModels_[k]->destroy(renderer());
            envModels_[k].reset();
        }
        if (!isPropKind(kind)) {
            continue;
        }
        const auto path = nu::Paths::resolveData(std::string("models/env/") + mapObjectKindName(kind) + ".glb");
        if (!std::filesystem::exists(path)) {
            continue;
        }
        if (auto model = nu::ModelAsset::load(renderer(), path)) {
            envModels_[k] = std::move(*model);
            NU_GAME_INFO("Loaded env model {}", path.string());
        }
    }
}

void GameApp::tryLoadUrns() {
    const auto path = nu::Paths::resolveData("models/prop/prop_ink_urn.glb");
    if (!std::filesystem::exists(path)) {
        NU_GAME_INFO("No urn prop at {} (arena will run without urns)", path.string());
        return;
    }

    auto model = nu::ModelAsset::load(renderer(), path);
    if (!model) {
        NU_GAME_INFO("Failed to load urn {}", path.string());
        return;
    }
    // Drawn wherever the map places an Urn (colliders come from the map, see props.cpp).
    urnProp_ = std::move(*model);
    NU_GAME_INFO("Loaded prop_ink_urn");
}

std::filesystem::path GameApp::tuningPath() const {
#if defined(NU_GAME_EDIT_SOURCE_ASSETS) && NU_GAME_EDIT_SOURCE_ASSETS
    // Dev builds read the source file, so a save while playing reaches the game without a build.
    const std::filesystem::path source = std::filesystem::path(NU_GAME_ASSET_SOURCE_DIR) / "data" / "tuning.json";
    if (std::filesystem::exists(source)) {
        return source;
    }
#endif
    return nu::Paths::resolveData("data/tuning.json");
}

void GameApp::loadTuningFile(bool reload) {
    const auto path = tuningPath();
    std::vector<std::string> warnings;
    std::string error;
    if (!loadTuning(path, tuning_, warnings, error)) {
        NU_LOG_WARN("Tuning not loaded ({}); keeping the {} values", error, reload ? "previous" : "built-in");
        return;
    }
    for (const std::string& w : warnings) {
        NU_LOG_WARN("tuning.json: {}", w);
    }
    NU_GAME_INFO("Tuning {} from {}", reload ? "reloaded" : "loaded", path.string());
    if (!reload) {
        return;
    }
    // Live values (damage, speeds, cooldowns, ranges) are read from tuning_ every use. Only the
    // values copied into running state need applying: max HP (keeping the HP fraction, so a full
    // bar stays full) and the clip.
    const auto rescale = [](float& hp, float& maxHp, float newMax) {
        if (newMax > 0.0f && maxHp > 0.0f && newMax != maxHp) {
            hp = std::min(newMax, hp * newMax / maxHp);
            maxHp = newMax;
        }
    };
    rescale(player_.hp, player_.maxHp, tuning_.player.maxHp);
    player_.shotsInClip = std::clamp(player_.shotsInClip, 0, std::max(0, tuning_.player.clipSize - 1));
    for (Enemy& enemy : enemies_) {
        rescale(enemy.hp, enemy.maxHp, archetype(enemy).maxHp);
    }
}

void GameApp::setupHotReload() {
#if defined(NU_GAME_EDIT_SOURCE_ASSETS) && NU_GAME_EDIT_SOURCE_ASSETS
    hotReload_.watch(tuningPath(), [this](const std::filesystem::path&) { loadTuningFile(true); });
#endif
    const auto modelsDir = nu::Paths::resolveData("models");
    hotReload_.watchDirectory(modelsDir, ".glb", [this](const std::filesystem::path& path) {
        if (path.filename() == "prop_ink_urn.glb") {
            renderer().waitIdle();
            if (urnProp_) {
                urnProp_->destroy(renderer());
                urnProp_.reset();
            }
            tryLoadUrns();
        } else if (path.parent_path().filename() == "env") {
            renderer().waitIdle();
            loadEnvModels();
        }
    });
}

void GameApp::loadAbilityIcons() {
    destroyAbilityIcons();
    const char* files[4] = {"ui/icons/icon_1.png", "ui/icons/icon_2.png", "ui/icons/icon_3.png",
                            "ui/icons/icon_ulti.png"};
    for (int i = 0; i < 4; ++i) {
        const auto path = nu::Paths::resolveData(files[i]);
        auto cpu = nu::loadTextureCpu(path);
        if (!cpu) {
            NU_GAME_INFO("Missing ability icon {}", path.string());
            continue;
        }
        // UNORM, not sRGB: ImGui draws straight to the UNORM swapchain without re-encoding, so an
        // sRGB view would linearize the icon and show it gamma-darkened.
        abilityIcons_[static_cast<size_t>(i)].image = nu::uploadTexture(renderer().device(), *cpu, false);
        abilityIcons_[static_cast<size_t>(i)].descriptor = ImGui_ImplVulkan_AddTexture(
            abilityIcons_[static_cast<size_t>(i)].image.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
}

void GameApp::destroyAbilityIcons() {
    for (UiIcon& icon : abilityIcons_) {
        if (icon.descriptor) {
            ImGui_ImplVulkan_RemoveTexture(icon.descriptor);
            icon.descriptor = VK_NULL_HANDLE;
        }
        renderer().device().destroyImage(icon.image);
    }
}

void GameApp::applySettings() {
    window().setFullscreen(settings_.fullscreen);
    input().setLookSensitivity(settings_.mouseSensitivity);
    applyVolumes();
    applyControls();
    ui::applyStyle(gui());
}

void GameApp::applyControls() {
    const InputBindings& b = settings_.controls;
    input().setMoveBindings(b[Action::MoveForward], b[Action::MoveBack], b[Action::MoveLeft], b[Action::MoveRight]);
    for (size_t i = 0; i < kActionCount; ++i) {
        std::string label = nu::inputBindingLabel(b.bind[i]);
        for (char& c : label) {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }
        actionKeyLabels_[i] = std::move(label);
    }
}

bool GameApp::actionDown(Action action) {
    return input().bindingDown(settings_.controls[action]);
}

bool GameApp::actionPressed(Action action) {
    return input().bindingPressed(settings_.controls[action]);
}

bool GameApp::consumeActionPressed(Action action) {
    return input().consumeBindingPressed(settings_.controls[action]);
}

bool GameApp::isSimulating() const {
    return screen_ == AppScreen::Playing && !skillTreeOpen_;
}

bool GameApp::playerInInkPool() {
    const nu::Vec3 p = character().position();
    for (const MapObject& obj : arenaMap_.objects) {
        if (obj.kind != MapObjectKind::InkPool) {
            continue;
        }
        if (flatDistance(p, obj.position) <= obj.radius * 1.6f) {
            return true;
        }
    }
    return false;
}

nu::Vec3 GameApp::playerFlatForward() {
    nu::Vec3 f = camera().forward();
    f.y = 0.0f;
    const float len = glm::length(f);
    if (len < 1.0e-4f) {
        return {0.0f, 0.0f, 1.0f};
    }
    return f / len;
}

nu::Vec3 GameApp::playerFlatMoveDir() {
    const nu::Vec2 move = input().moveAxis();
    if (glm::length(move) < 0.15f) {
        return playerFlatForward();
    }
    const nu::Vec3 forward = playerFlatForward();
    const nu::Vec3 right = glm::normalize(glm::cross(forward, nu::Vec3{0.0f, 1.0f, 0.0f}));
    nu::Vec3 dir = right * move.x + forward * move.y;
    const float len = glm::length(dir);
    if (len < 1.0e-4f) {
        return forward;
    }
    return dir / len;
}

void GameApp::enterMainMenu() {
    closeSkillTree();
    screen_ = AppScreen::MainMenu;
    gameplayActive_ = false;
    freeCameraMode_ = false;
    camera().setMode(nu::CameraMode::ThirdPerson);
    input().setRelativeMouse(false);
}

void GameApp::openSettings(AppScreen returnScreen) {
    closeSkillTree();
    settingsReturn_ = returnScreen;
    settingsTab_ = SettingsTab::General;
    screen_ = AppScreen::Settings;
    gameplayActive_ = false;
    input().setRelativeMouse(false);
}

void GameApp::closeSettings() {
    playUiBack();
    applySettings();
    saveSettings(settings_);
    if (settingsReturn_ == AppScreen::Paused) {
        screen_ = AppScreen::Paused;
        return;
    }
    enterMainMenu();
}

void GameApp::startPlay() {
    if (std::filesystem::exists(arenaMapPath())) {
        loadArenaMap(arenaMapPath(), arenaMap_);
    }
    rebuildMapCollisions();
    rescanSounds(); // dev: pick up sound files dropped in since the last run
    restartWorldLoops();
    resetEncounter();
    screen_ = AppScreen::Playing;
    gameplayActive_ = true;
    freeCameraMode_ = false;
    camera().setMode(nu::CameraMode::ThirdPerson);
    camera().yaw = -90.0f;
    camera().pitch = kCameraPitch;
    skillTreeOpen_ = false;
    input().setRelativeMouse(true);
}

// ---- Intro: Scoriath wakes on the shore of Inkin (PLAYTEST point 4) ----------------------------
// The camera starts low over the water in the mist, drifts in to his shoulder while his cracks
// reignite, then hands over control and the arena banner. Any key skips it.

void GameApp::startIntro() {
    startPlay();
    screen_ = AppScreen::Intro;
    gameplayActive_ = false;
    introTime_ = 0.0f;
    playerAnim_.trigger(PlayerAction::Wake, nu::Vec3{0.0f}, kIntroLieTime);
    updateIntro(0.0f);
}

void GameApp::updateIntro(float dt) {
    if (screen_ != AppScreen::Intro) {
        return;
    }
    introTime_ += dt;
    // Keys are skipped from the fixed step (pollIntroSkip), where press latches live; the mouse
    // edge is per frame, so it is read here.
    const bool skip = introTime_ > kIntroSkipDelay && input().mousePressed(nu::MouseButton::Left);
    if (skip || introTime_ >= kIntroDuration) {
        finishIntro();
        return;
    }
    const float t = std::clamp(introTime_ / kIntroCameraTime, 0.0f, 1.0f);
    const float s = t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); // smootherstep
    camera().setMode(nu::CameraMode::ThirdPerson);
    camera().yaw = -90.0f + 32.0f * (1.0f - s);
    camera().pitch = kIntroStartPitch + (kCameraPitch - kIntroStartPitch) * s;
    camera().setDistance(kIntroStartDistance + (kCameraDistance - kIntroStartDistance) * s);
    camera().setTarget(character().position());
    camera().update();
}

void GameApp::pollIntroSkip() {
    // Consume the press either way, so a key hit during the first moment can't carry over.
    // Enter, or the Ultimate / Barrier keys (Space / E by default).
    bool pressed = input().consumeKeyPressed(nu::Key::Enter);
    pressed |= consumeActionPressed(Action::Ultimate);
    pressed |= consumeActionPressed(Action::Barrier);
    if (pressed && introTime_ > kIntroSkipDelay) {
        finishIntro();
    }
}

void GameApp::finishIntro() {
    if (screen_ != AppScreen::Intro) {
        return;
    }
    screen_ = AppScreen::Playing;
    gameplayActive_ = true;
    camera().yaw = -90.0f;
    camera().pitch = kCameraPitch;
    camera().setDistance(kCameraDistance);
    playerAnim_.reset(playerAnimInput());
    // The key or click that skipped must not also cast: drop every latched press, ignore
    // abilities for a moment, and don't fire until the mouse button has been let go.
    input().clearPressedLatches();
    abilityInputLockout_ = kIntroAbilityLockout;
    requireFireRelease_ = true;
    NU_GAME_INFO("Intro finished after {:.1f}s", introTime_);
}

void GameApp::pauseGame() {
    if (screen_ != AppScreen::Playing) {
        return;
    }
    closeSkillTree();
    screen_ = AppScreen::Paused;
    gameplayActive_ = false;
    input().setRelativeMouse(false);
}

void GameApp::resumeGame() {
    if (screen_ != AppScreen::Paused) {
        return;
    }
    screen_ = AppScreen::Playing;
    gameplayActive_ = true;
    input().setRelativeMouse(true);
}

void GameApp::resetEncounter() {
    player_ = PlayerCombat{};
    player_.maxHp = tuning_.player.maxHp;
    player_.hp = player_.maxHp;
    skills_ = SkillTreeState{};
    projectiles_.clear();
    scorchZones_.clear();
    trailParticles_.clear();
    meleeVfx_.clear();
    damageNumbers_.clear();
    nox_ = 0;
    pureNox_ = 0;
    hitstopTimer_ = 0.0f;
    cameraKickPitch_ = 0.0f;
    skillTreeOpen_ = false;
    character().setPosition(spawnPosition());
    camera().yaw = -90.0f; // face the gate from the shore spawn
    camera().pitch = kCameraPitch;
    camera().setTarget(character().position());
    camera().update();
    playerAnim_.reset(playerAnimInput());
    syncEnemiesFromMap();
    resetEncounterState();
}

nu::Vec3 GameApp::spawnPosition() const {
    // The map's spawn y is an editor marker height, not the ground: stand the capsule on the
    // landing slab so he wakes on the stone instead of dropping onto it.
    return {arenaMap_.spawnPoint.x, kPlayerFootOffset + kSpawnGroundClearance, arenaMap_.spawnPoint.z};
}

void GameApp::killPlayer() {
    if (screen_ != AppScreen::Playing && screen_ != AppScreen::Paused) {
        return;
    }
    closeSkillTree();
    player_.hp = 0.0f;
    sounds_.play(Sfx::PlayerDeath);
    playerAnim_.trigger(PlayerAction::Death);
    screen_ = AppScreen::Death;
    gameplayActive_ = false;
    input().setRelativeMouse(false);
    projectiles_.clear();
    NU_GAME_INFO("Player died");
}

void GameApp::onEscapePressed() {
    if (skillTreeOpen_) {
        playUiBack();
        closeSkillTree();
        return;
    }
    if (screen_ == AppScreen::MapEditor) {
        leaveMapEditor(true);
        return;
    }
    if (screen_ == AppScreen::Settings) {
        if (capturingAction_ >= 0) { // Esc cancels a rebind, it does not close Settings
            cancelControlCapture();
            return;
        }
        closeSettings();
        return;
    }
    if (screen_ == AppScreen::Playing) {
        pauseGame();
        return;
    }
    if (screen_ == AppScreen::Intro) {
        finishIntro();
        return;
    }
    if (screen_ == AppScreen::Paused) {
        playUiBack();
        resumeGame();
        return;
    }
    if (screen_ == AppScreen::Death) {
        enterMainMenu();
        return;
    }
    requestQuit();
}

void GameApp::updateNextLevelTrigger() {
    if (character().position().y < -6.0f) {
        // Safety net: never strand the player under the island.
        character().setPosition(spawnPosition());
    }
    if (exitOpen() && flatDistance(character().position(), arenaMap_.nextLevelPoint) <= kNextLevelRadius) {
        NU_GAME_INFO("Reached next-level marker â€” returning to main menu");
        enterMainMenu();
    }
}

void GameApp::onFixedUpdate(float dt) {
    updateHitFeel(dt);

    if (input().consumeKeyPressed(nu::Key::F11)) {
        settings_.fullscreen = !settings_.fullscreen;
        window().setFullscreen(settings_.fullscreen);
        saveSettings(settings_);
    }
    if (screen_ == AppScreen::Playing && consumeActionPressed(Action::SkillTree)) {
        toggleSkillTree();
    }

    if (screen_ == AppScreen::MapEditor) {
        gameplayActive_ = true;
        freeCameraMode_ = true;
        Application::onFixedUpdate(dt);
        updateMapEditor(dt);
        return;
    }

    if (!isSimulating()) {
        gameplayActive_ = false;
        Application::onFixedUpdate(dt);
        if (screen_ == AppScreen::Intro) {
            character().update(dt, nu::Vec3{0.0f}, false); // settle onto the shore (no input)
            pollIntroSkip();
        }
        if (screen_ == AppScreen::Death || screen_ == AppScreen::Intro) {
            updatePlayerAnimation(dt); // the fall plays out behind the death screen; the wake-up in the intro
        }
        return;
    }

    gameplayActive_ = true;
    updatePlayerMoveSpeed();

    if (hitstopTimer_ > 0.0f) {
        Application::onFixedUpdate(dt);
        return;
    }

    Application::onFixedUpdate(dt);
    updateCombat(dt);
    updateFootsteps();
    updateEnemyAi(dt);
    updateEncounter(dt);
    updateProjectiles(dt);
    updateZonesAndBurns(dt);
    updateVfx(dt);
    updateDamageNumbers(dt);
    updateNextLevelTrigger();
    updatePlayerAnimation(dt);
}

void GameApp::onVariableUpdate(float dt) {
    Application::onVariableUpdate(dt);
    hotReload_.poll();
    menuTime_ += dt;
    screenTime_ += dt;
    screenFade_ = std::max(0.0f, screenFade_ - dt / 0.35f);
    hitMarker_ = std::max(0.0f, hitMarker_ - dt * 5.0f);
    updateMenuCamera(dt);
    updateIntro(dt);
    for (const MapObject& obj : arenaMap_.objects) {
        if (obj.kind == MapObjectKind::Brazier) {
            motes_.emitEmbers(brazierFirePosition(obj), 6.0f, dt);
        }
    }
    motes_.update(dt);
    updateAudio(dt);
}

} // namespace nine
