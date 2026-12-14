#include "game_app.hpp"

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
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <iterator>
#include <limits>
#include <optional>

namespace nine {
namespace {

constexpr float kFireballSpeed = 36.0f; // was 28: read as sluggish (PLAYTEST #8)
constexpr float kFireballLifetime = 3.0f;
constexpr float kImpRadius = 0.55f;
constexpr float kImpHalfHeight = 0.9f;
constexpr float kHitFlashDuration = 0.18f;
constexpr float kImpRoamSpeed = 1.7f;
constexpr float kImpChaseSpeed = 4.6f;
constexpr float kImpRetreatSpeed = 2.1f;
constexpr float kImpDesiredRange = 7.5f;
constexpr float kImpAttackRange = 11.0f;
constexpr float kImpAttackInterval = 1.35f;
constexpr float kImpWindupDuration = 0.45f;
constexpr float kImpWindupFlashDuration = 0.45f;
constexpr float kImpSpitSpeed = 24.0f;
constexpr float kImpSpitGravity = 16.0f;
constexpr float kImpSpitDamage = 40.0f;
constexpr float kMeleeRange = 3.0f; // reach of a 2.3 m body (was 2.6 at 1.8 m)
constexpr float kMeleeHalfAngleCos = 0.25f;
constexpr float kMeleeDamage = 100.0f;
constexpr float kMeleeKnockback = 3.2f;
constexpr float kDashDistance = 6.9f;
constexpr float kScorchDuration = 3.0f;
constexpr float kScorchDps = 10.0f;
constexpr float kScorchTickInterval = 0.5f;
constexpr float kBarrierDuration = 4.0f;
constexpr float kUltDuration = 10.0f;
constexpr float kUltFireInterval = 0.12f;
constexpr float kUltReloadDuration = 0.65f;
constexpr float kUltFireDamage = 80.0f;
constexpr float kBurnDuration = 2.0f;
constexpr float kBurnDps = 10.0f;
constexpr float kBurnTickInterval = 0.5f;
constexpr float kLowHpThreshold = 0.25f;
constexpr float kHitstopLight = 0.035f;
constexpr float kHitstopHeavy = 0.055f;
constexpr float kCameraKickLight = 0.55f;
constexpr float kCameraKickHeavy = 1.1f;
constexpr float kDashSpeedBuffDuration = 2.0f;
constexpr float kDashSpeedBuffMul = 1.5f;
constexpr float kBarrierNovaDamage = 50.0f;
constexpr float kBarrierNovaRadius = 4.6f;
constexpr float kBarrierNovaKnockback = 4.0f;
constexpr float kNextLevelRadius = 1.6f;
constexpr int kMinorSkillCost = 2;
constexpr float kCameraDistance = 6.0f;
constexpr float kCameraPitch = -12.0f; // near eye level: the arena reads full-size, not as a diorama
constexpr float kCameraFov = 55.0f;
constexpr float kCameraShoulder = 0.55f;
constexpr float kIntroDuration = 8.0f;
constexpr float kIntroLieTime = 2.8f; // he lies still this long, then gets up (wake clip at 0.6x)
constexpr float kIntroCameraTime = 6.8f;
constexpr float kIntroSkipDelay = 0.6f;      // a key still held from the menu can't skip
constexpr float kIntroAbilityLockout = 0.4f; // after the intro: no ability from the skip key
constexpr float kIntroStartDistance = 15.0f;
constexpr float kIntroStartPitch = -1.5f; // low over the water
constexpr float kAimMaxDistance = 60.0f;
constexpr float kSpawnGroundClearance = kSpawnLandingTop * kArenaScaleV2 + 0.005f; // on the landing slab's collider
constexpr int kMajorSkillCost = 5;

[[nodiscard]] bool projectWorldToScreen(const nu::Camera& camera, const nu::Vec3& world, float fbWidth,
                                        float fbHeight, nu::Vec2& outScreen) {
    const nu::Vec4 clip = camera.viewProjection() * nu::Vec4{world.x, world.y, world.z, 1.0f};
    if (clip.w <= 0.001f) {
        return false;
    }
    const nu::Vec3 ndc = nu::Vec3{clip.x, clip.y, clip.z} / clip.w;
    if (ndc.z < -1.0f || ndc.z > 1.0f) {
        return false;
    }
    outScreen.x = (ndc.x * 0.5f + 0.5f) * fbWidth;
    outScreen.y = (ndc.y * 0.5f + 0.5f) * fbHeight;
    return true;
}

[[nodiscard]] bool pointHitsCapsule(const nu::Vec3& point, const nu::Vec3& feet, float radius, float halfHeight,
                                    float projRadius) {
    const nu::Vec3 center = feet + nu::Vec3{0.0f, halfHeight, 0.0f};
    const nu::Vec3 delta = point - center;
    const float radii = radius + projRadius;
    const float dxz = std::sqrt(delta.x * delta.x + delta.z * delta.z);
    if (dxz > radii) {
        return false;
    }
    return std::abs(delta.y) <= (halfHeight + projRadius);
}

/// Ray `origin + dir * t` (dir normalised) against the same upright hit volume pointHitsCapsule
/// uses (a cylinder from `feet` up 2 * halfHeight). Returns the entry t, if any.
[[nodiscard]] std::optional<float> rayHitsCapsule(const nu::Vec3& origin, const nu::Vec3& dir, const nu::Vec3& feet,
                                                  float radius, float halfHeight) {
    const float bottom = feet.y;
    const float top = feet.y + 2.0f * halfHeight;
    const float ox = origin.x - feet.x;
    const float oz = origin.z - feet.z;
    const float a = dir.x * dir.x + dir.z * dir.z;
    float t0 = -std::numeric_limits<float>::infinity();
    float t1 = std::numeric_limits<float>::infinity();
    if (a > 1.0e-8f) {
        const float b = ox * dir.x + oz * dir.z;
        const float c = ox * ox + oz * oz - radius * radius;
        const float disc = b * b - a * c;
        if (disc < 0.0f) {
            return std::nullopt;
        }
        const float sq = std::sqrt(disc);
        t0 = (-b - sq) / a;
        t1 = (-b + sq) / a;
    } else if (ox * ox + oz * oz > radius * radius) {
        return std::nullopt; // vertical ray outside the circle
    }
    // Clip the slab between bottom and top.
    if (std::abs(dir.y) > 1.0e-8f) {
        float ya = (bottom - origin.y) / dir.y;
        float yb = (top - origin.y) / dir.y;
        if (ya > yb) {
            std::swap(ya, yb);
        }
        t0 = std::max(t0, ya);
        t1 = std::min(t1, yb);
    } else if (origin.y < bottom || origin.y > top) {
        return std::nullopt;
    }
    if (t0 > t1 || t1 < 0.0f) {
        return std::nullopt;
    }
    return std::max(t0, 0.0f);
}

[[nodiscard]] float flatDistance(const nu::Vec3& a, const nu::Vec3& b) {
    const float dx = a.x - b.x;
    const float dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

[[nodiscard]] nu::Vec3 flatDir(const nu::Vec3& from, const nu::Vec3& to) {
    nu::Vec3 d{to.x - from.x, 0.0f, to.z - from.z};
    const float len = glm::length(d);
    if (len < 1.0e-4f) {
        return {0.0f, 0.0f, 1.0f};
    }
    return d / len;
}

[[nodiscard]] ImTextureRef texRef(VkDescriptorSet set) {
    return ImTextureRef{static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(set))};
}

} // namespace

GameApp::GameApp() : nu::Application(nu::ApplicationDesc{"Nine Under", 1600, 900, false}) {}

void GameApp::configureCharacter(nu::CharacterDesc& desc) {
    desc.radius = kPlayerCapsuleRadius;
    desc.halfHeight = kPlayerCapsuleHalfHeight;
}

void GameApp::onInit() {
    NU_GAME_INFO("Game init - Arena I (The Grey Threshold) v{}.{}.{}", NU_VERSION_MAJOR, NU_VERSION_MINOR,
                 NU_VERSION_PATCH);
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

void GameApp::setupHotReload() {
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
    ui::applyStyle(gui());
}

bool GameApp::isSimulating() const {
    return screen_ == AppScreen::Playing && !skillTreeOpen_;
}

bool GameApp::barrierActive() const {
    return player_.barrierTimer > 0.0f && player_.barrierHp > 0.0f;
}

bool GameApp::ultActive() const {
    return player_.ultTimer > 0.0f;
}

float GameApp::currentFireInterval() const {
    return ultActive() ? kUltFireInterval : player_.fireInterval;
}

float GameApp::currentReloadDuration() const {
    return ultActive() ? kUltReloadDuration : player_.reloadDuration;
}

float GameApp::currentFireDamage() const {
    return ultActive() ? kUltFireDamage : 60.0f;
}

float GameApp::gui() const {
    return std::clamp(settings_.guiScale, 0.75f, 2.5f);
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

float GameApp::impMoveMultiplier(const ImpEnemy& imp) const {
    for (const ScorchZone& z : scorchZones_) {
        if (flatDistance(imp.position, z.position) <= z.radius) {
            return 0.5f;
        }
    }
    return 1.0f;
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

void GameApp::enterMapEditor() {
    closeSkillTree();
    saveArenaMap(arenaMapPath(), arenaMap_);
    screen_ = AppScreen::MapEditor;
    gameplayActive_ = true;
    freeCameraMode_ = true;
    camera().setMode(nu::CameraMode::Free);
    camera().setPosition(nu::Vec3{0.0f, 18.0f, 28.0f});
    camera().yaw = -90.0f;
    camera().pitch = -35.0f;
    camera().update();
    input().setRelativeMouse(false);
    editorSelection_ = -3;
    editorDragging_ = false;
}

void GameApp::leaveMapEditor(bool save) {
    if (save) {
        saveArenaMap(arenaMapPath(), arenaMap_);
    }
    rebuildMapCollisions();
    restartWorldLoops(); // braziers / ink pools may have moved
    freeCameraMode_ = false;
    camera().setMode(nu::CameraMode::ThirdPerson);
    enterMainMenu();
}

void GameApp::playUiBack() {
    sounds_.play(Sfx::UiBack);
    uiBackPlayed_ = true; // the click that pressed BACK doesn't also confirm
}

void GameApp::updateUiSounds() {
    // Hover: when the pointer moves onto another widget (menus, settings, skill tree, editor).
    const ImGuiID hovered = ImGui::IsAnyItemHovered() ? ImGui::GetHoveredID() : 0;
    uiHoverCooldown_ = std::max(0.0f, uiHoverCooldown_ - ImGui::GetIO().DeltaTime);
    if (hovered != 0 && hovered != uiHoveredId_ && uiHoverCooldown_ <= 0.0f) {
        sounds_.play(Sfx::UiHover);
        uiHoverCooldown_ = 0.06f;
    }
    uiHoveredId_ = hovered;
    if (!uiBackPlayed_ && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsAnyItemHovered()) {
        sounds_.play(Sfx::UiConfirm);
    }
    uiBackPlayed_ = false;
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
    bool pressed = false;
    for (const nu::Key key : {nu::Key::Space, nu::Key::E, nu::Key::Enter}) {
        pressed |= input().consumeKeyPressed(key);
    }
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

void GameApp::drawIntroOverlay() {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    // Letterbox bars slide away as control nears.
    const float bars = 1.0f - std::clamp((introTime_ - (kIntroDuration - 1.2f)) / 1.0f, 0.0f, 1.0f);
    const float barH = size.y * 0.09f * bars;
    dl->AddRectFilled({0.0f, 0.0f}, {size.x, barH}, IM_COL32(0, 0, 0, 255));
    dl->AddRectFilled({0.0f, size.y - barH}, {size.x, size.y}, IM_COL32(0, 0, 0, 255));
    const float hint = std::clamp((introTime_ - 1.0f) / 0.8f, 0.0f, 1.0f) * bars;
    if (hint > 0.0f) {
        const float px = std::max(14.0f, size.y * 0.017f);
        ui::textCentered(dl, ui::fonts().semibold, px, size.x * 0.5f, size.y - barH * 0.5f - px * 0.5f,
                         IM_COL32(200, 190, 170, static_cast<int>(150.0f * hint)), "SPACE  -  skip");
    }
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

void GameApp::syncImpsFromMap() {
    imps_.clear();
    for (const MapObject& obj : arenaMap_.objects) {
        if (obj.kind != MapObjectKind::Imp) {
            continue;
        }
        ImpEnemy imp{};
        imp.spawnPosition = obj.position;
        imp.position = obj.position;
        imp.roamTarget = obj.position;
        imp.aggroRadius = obj.aggroRadius > 0.5f ? obj.aggroRadius : 16.0f;
        imp.hp = imp.maxHp;
        imp.attackCooldown = 0.6f;
        pickImpRoamTarget(imp);
        imps_.push_back(imp);
    }
}

void GameApp::resetEncounter() {
    player_ = PlayerCombat{};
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
    syncImpsFromMap();
    resetEncounterState();
}

nu::Vec3 GameApp::spawnPosition() const {
    // The map's spawn y is an editor marker height, not the ground: stand the capsule on the
    // landing slab so he wakes on the stone instead of dropping onto it.
    return {arenaMap_.spawnPoint.x, kPlayerFootOffset + kSpawnGroundClearance, arenaMap_.spawnPoint.z};
}

void GameApp::pickImpRoamTarget(ImpEnemy& imp) {
    std::uniform_real_distribution<float> dist(-6.0f, 6.0f);
    imp.roamTarget = arena_.island.clampInside(imp.spawnPosition + nu::Vec3{dist(rng_), 0.0f, dist(rng_)}, 1.0f);
    imp.roamRetargetTimer = std::uniform_real_distribution<float>(2.5f, 4.5f)(rng_);
}

void GameApp::killImp(ImpEnemy& imp) {
    if (!imp.alive) {
        return;
    }
    imp.hp = 0.0f;
    imp.alive = false;
    imp.aggroed = false;
    imp.windingUp = false;
    imp.windupTimer = 0.0f;
    imp.windupFlashTimer = 0.0f;
    imp.burnStacks.clear();
    ++nox_;
    ++pureNox_;

    sounds_.playAt(Sfx::ImpDeath, imp.position + nu::Vec3{0.0f, 1.0f, 0.0f});
    NU_GAME_INFO("Imp died (+1 Nox, +1 Pure Nox)");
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

void GameApp::toggleSkillTree() {
    if (screen_ != AppScreen::Playing) {
        return;
    }
    skillTreeOpen_ = !skillTreeOpen_;
    if (skillTreeOpen_) {
        gameplayActive_ = false;
        input().setRelativeMouse(false);
    } else {
        gameplayActive_ = true;
        input().setRelativeMouse(true);
    }
}

void GameApp::closeSkillTree() {
    if (!skillTreeOpen_) {
        return;
    }
    skillTreeOpen_ = false;
    if (screen_ == AppScreen::Playing) {
        gameplayActive_ = true;
        input().setRelativeMouse(true);
    }
}

void GameApp::tryUnlockSkill(int nodeId) {
    switch (nodeId) {
    case 1:
        if (!skills_.minorDashSteer && nox_ >= kMinorSkillCost) {
            nox_ -= kMinorSkillCost;
            skills_.minorDashSteer = true;
            sounds_.play(Sfx::SkillUnlock);
        }
        break;
    case 2:
        if (!skills_.minorBarrierReload && nox_ >= kMinorSkillCost) {
            nox_ -= kMinorSkillCost;
            skills_.minorBarrierReload = true;
            sounds_.play(Sfx::SkillUnlock);
        }
        break;
    case 3:
        if (skills_.minorDashSteer && !skills_.majorDashSpeed && pureNox_ >= kMajorSkillCost) {
            pureNox_ -= kMajorSkillCost;
            skills_.majorDashSpeed = true;
            sounds_.play(Sfx::SkillUnlock);
        }
        break;
    case 4:
        if (skills_.minorBarrierReload && !skills_.majorBarrierNova && pureNox_ >= kMajorSkillCost) {
            pureNox_ -= kMajorSkillCost;
            skills_.majorBarrierNova = true;
            sounds_.play(Sfx::SkillUnlock);
        }
        break;
    default:
        break;
    }
}

void GameApp::spawnDamageNumber(const nu::Vec3& worldPos, float amount) {
    if (!settings_.showDamageNumbers) {
        return;
    }
    DamageNumber dn;
    dn.worldPos = worldPos;
    dn.amount = amount;
    damageNumbers_.push_back(dn);
}

void GameApp::triggerHitFeel(bool heavy) {
    hitMarker_ = 1.0f;
    hitstopTimer_ = std::max(hitstopTimer_, heavy ? kHitstopHeavy : kHitstopLight);
    const float kick = heavy ? kCameraKickHeavy : kCameraKickLight;
    camera().pitch = std::clamp(camera().pitch - kick, -89.0f, 89.0f);
    cameraKickPitch_ = kick;
    camera().update();
}

void GameApp::updateHitFeel(float dt) {
    if (hitstopTimer_ > 0.0f) {
        hitstopTimer_ = std::max(0.0f, hitstopTimer_ - dt);
    }
    if (cameraKickPitch_ > 0.001f) {
        const float recover = std::min(cameraKickPitch_, cameraKickPitch_ * dt * 14.0f + dt * 2.0f);
        camera().pitch = std::clamp(camera().pitch + recover, -89.0f, 89.0f);
        cameraKickPitch_ = std::max(0.0f, cameraKickPitch_ - recover);
        camera().update();
    }
}

void GameApp::updatePlayerMoveSpeed() {
    float mul = 1.0f;
    if (playerInInkPool()) {
        mul *= 0.5f;
    }
    if (player_.dashSpeedTimer > 0.0f) {
        mul *= kDashSpeedBuffMul;
    }
    character().setMoveSpeedMultiplier(mul);
}

void GameApp::damageImp(ImpEnemy& imp, float amount, const nu::Vec3& hitPos, bool applyBurn) {
    if (!imp.alive || imp.riseTimer > 0.0f) {
        return;
    }
    imp.hp = std::max(0.0f, imp.hp - amount);
    imp.hitFlashTimer = kHitFlashDuration;
    spawnDamageNumber(hitPos + nu::Vec3{0.0f, 0.35f, 0.0f}, amount);

    if (applyBurn) {
        imp.burnStacks.push_back(kBurnDuration);
    }

    // Damage always aggroes, even outside aggro radius.
    if (!imp.aggroed) {
        imp.aggroed = true;
        imp.ai = ImpAiState::Aggro;
    }

    if (imp.hp <= 0.0f) {
        killImp(imp);
    }
}

void GameApp::damagePlayer(float amount, const nu::Vec3& hitPos) {
    if (!isSimulating()) {
        return;
    }
    player_.hp = std::max(0.0f, player_.hp - amount);
    player_.damageFlash = std::max(player_.damageFlash, 0.45f);
    spawnDamageNumber(hitPos + nu::Vec3{0.0f, 0.5f, 0.0f}, amount);
    if (player_.hp > 0.0f && hurtSoundCooldown_ <= 0.0f) {
        sounds_.play(Sfx::PlayerHurt);
        hurtSoundCooldown_ = 0.3f;
    }
    if (player_.hp > 0.0f) {
        playerAnim_.trigger(PlayerAction::Hit);
    }

    if (player_.hp <= 0.0f) {
        killPlayer();
    }
}

void GameApp::tryFireProjectile() {
    if (player_.fireCooldown > 0.0f || player_.reloading) {
        return;
    }

    // Over-the-shoulder camera: fire from the shoulder toward what the crosshair is on, not
    // parallel to the camera ray.
    const nu::Vec3 camFwd = camera().forward();
    if (glm::dot(camFwd, camFwd) < 1.0e-6f) {
        return;
    }
    const nu::Vec3 aimPoint = crosshairAimPoint();
    const nu::Vec3 shoulder = character().position() + nu::Vec3{0.0f, kPlayerShoulderAboveCenter, 0.0f};
    nu::Vec3 dir = aimPoint - shoulder;
    if (glm::dot(dir, dir) < 1.0e-4f) {
        dir = camFwd;
    }
    dir = glm::normalize(dir);

    Projectile proj;
    proj.position = shoulder + dir * 0.8f;
    proj.velocity = dir * kFireballSpeed;
    proj.lifetime = kFireballLifetime;
    proj.damage = currentFireDamage();
    proj.owner = ProjectileOwner::Player;
    proj.appliesBurn = ultActive();
    projectiles_.push_back(proj);

    player_.fireCooldown = currentFireInterval();
    sounds_.play(Sfx::FireballCast);
    playerAnim_.trigger(PlayerAction::Cast);
    ++player_.shotsInClip;
    if (player_.shotsInClip >= player_.clipSize) {
        player_.reloading = true;
        player_.reloadTimer = currentReloadDuration();
        player_.shotsInClip = 0;
        sounds_.play(Sfx::Reload);
        playerAnim_.trigger(PlayerAction::Reload, nu::Vec3{0.0f}, player_.reloadTimer);
    }
}

nu::Vec3 GameApp::crosshairAimPoint() {
    // The first thing under the crosshair: an enemy, a prop / wall / the ground (physics), or a
    // far point. The shot leaves the shoulder, so aiming at anything else misses by parallax.
    const nu::Vec3 origin = camera().position();
    const nu::Vec3 dir = glm::normalize(camera().forward());
    const nu::Vec3 shoulder = character().position() + nu::Vec3{0.0f, kPlayerShoulderAboveCenter, 0.0f};
    // Ignore anything between the camera and Scoriath (a column behind him, the camera inside a prop).
    const float nearT = std::max(0.0f, glm::dot(shoulder - origin, dir));
    float bestT = kAimMaxDistance;
    if (const auto hit = physics().raycast(origin + dir * nearT, dir, kAimMaxDistance - nearT)) {
        bestT = std::min(bestT, nearT + hit->distance);
    }
    if (dir.y < -1.0e-3f) {
        bestT = std::min(bestT, std::max(nearT, -origin.y / dir.y)); // ground beyond the collider
    }
    for (const ImpEnemy& imp : imps_) {
        if (!imp.alive || imp.riseTimer > 0.0f) {
            continue;
        }
        if (const auto t = rayHitsCapsule(origin, dir, imp.position, kImpRadius, kImpHalfHeight); t && *t >= nearT) {
            bestT = std::min(bestT, *t);
        }
    }
    return origin + dir * bestT;
}

void GameApp::tryMeleeAttack() {
    if (player_.meleeCooldown > 0.0f) {
        return;
    }
    player_.meleeCooldown = player_.meleeCooldownDuration;

    const nu::Vec3 origin = character().position() + nu::Vec3{0.0f, 0.45f, 0.0f}; // chest height
    const nu::Vec3 forward = playerFlatForward();

    MeleeSlashVfx slash;
    slash.position = origin + forward * 1.1f;
    slash.forward = forward;
    meleeVfx_.push_back(slash);
    sounds_.play(Sfx::SlashSwing);
    playerAnim_.trigger(PlayerAction::Slash);
    bool hitSoundPlayed = false;

    for (ImpEnemy& imp : imps_) {
        if (!imp.alive || imp.riseTimer > 0.0f) {
            continue;
        }
        const float dist = flatDistance(origin, imp.position);
        if (dist > kMeleeRange || dist < 1.0e-3f) {
            continue;
        }
        const nu::Vec3 toFlat = flatDir(origin, imp.position);
        if (glm::dot(forward, toFlat) < kMeleeHalfAngleCos) {
            continue;
        }
        damageImp(imp, kMeleeDamage, imp.position + nu::Vec3{0.0f, 1.2f, 0.0f}, ultActive());
        triggerHitFeel(true);
        if (imp.alive) {
            imp.position += toFlat * kMeleeKnockback;
        }
        if (!hitSoundPlayed) {
            sounds_.playAt(Sfx::SlashHit, imp.position + nu::Vec3{0.0f, 1.0f, 0.0f});
            hitSoundPlayed = true;
        }
    }
}

void GameApp::tryDash() {
    if (player_.dashCooldown > 0.0f) {
        return;
    }
    player_.dashCooldown = player_.dashCooldownDuration;

    const nu::Vec3 dir = skills_.minorDashSteer ? playerFlatMoveDir() : playerFlatForward();
    const nu::Vec3 start = character().position();
    const nu::Vec3 end = dashDestination(start, dir);
    character().setPosition(end);
    lastStepPos_ = end; // no footstep burst from the teleport
    sounds_.play(Sfx::Dash);
    playerAnim_.trigger(PlayerAction::Dash, dir);

    if (skills_.majorDashSpeed) {
        player_.dashSpeedTimer = kDashSpeedBuffDuration;
    }

    constexpr int kSegments = 8;
    for (int i = 0; i <= kSegments; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSegments);
        ScorchZone zone;
        zone.position = start + (end - start) * t;
        zone.position.y = 0.02f;
        zone.remaining = kScorchDuration;
        scorchZones_.push_back(zone);
    }
}

void GameApp::tryBarrier() {
    if (player_.barrierCooldown > 0.0f || barrierActive()) {
        return;
    }
    player_.barrierCooldown = player_.barrierCooldownDuration;
    player_.barrierTimer = kBarrierDuration;
    player_.barrierHp = player_.maxHp * 0.5f;
    sounds_.play(Sfx::BarrierUp);
    playerAnim_.trigger(PlayerAction::Barrier);
}

void GameApp::tryUltimate() {
    if (player_.ultCooldown > 0.0f || ultActive()) {
        return;
    }
    player_.ultCooldown = player_.ultCooldownDuration;
    player_.ultTimer = kUltDuration;
    NU_GAME_INFO("Ultimate started");
    sounds_.play(Sfx::UltStart);
    playerAnim_.trigger(PlayerAction::Ult);
    player_.reloading = false;
    player_.reloadTimer = 0.0f;
    player_.shotsInClip = 0;
}

void GameApp::tryReload() {
    if (player_.reloading || player_.shotsInClip <= 0) {
        return;
    }
    player_.reloading = true;
    player_.reloadTimer = currentReloadDuration();
    player_.shotsInClip = 0;
    sounds_.play(Sfx::Reload);
    playerAnim_.trigger(PlayerAction::Reload, nu::Vec3{0.0f}, player_.reloadTimer);
}

void GameApp::onBarrierExpired() {
    if (skills_.minorBarrierReload) {
        player_.reloading = false;
        player_.reloadTimer = 0.0f;
        player_.shotsInClip = 0;
    }
    if (skills_.majorBarrierNova) {
        triggerBarrierNova();
    }
}

void GameApp::triggerBarrierNova() {
    const nu::Vec3 origin = character().position();
    for (ImpEnemy& imp : imps_) {
        if (!imp.alive || imp.riseTimer > 0.0f) {
            continue;
        }
        if (flatDistance(origin, imp.position) > kBarrierNovaRadius) {
            continue;
        }
        const nu::Vec3 push = flatDir(origin, imp.position);
        damageImp(imp, kBarrierNovaDamage, imp.position + nu::Vec3{0.0f, 1.0f, 0.0f}, false);
        if (imp.alive) {
            imp.position += push * kBarrierNovaKnockback;
        }
    }
    triggerHitFeel(true);
    sounds_.play(Sfx::BarrierNova);
}

void GameApp::beginImpWindup(ImpEnemy& imp) {
    if (!imp.alive || imp.windingUp) {
        return;
    }
    imp.windingUp = true;
    imp.windupTimer = kImpWindupDuration;
    imp.windupFlashTimer = kImpWindupFlashDuration;
    sounds_.playAt(Sfx::ImpWindup, imp.position + nu::Vec3{0.0f, 1.2f, 0.0f});
}

void GameApp::spawnImpSpit(ImpEnemy& imp) {
    const nu::Vec3 start = imp.position + nu::Vec3{0.0f, 1.25f, 0.0f};
    const nu::Vec3 target = character().position() + nu::Vec3{0.0f, 0.3f, 0.0f}; // his chest
    const nu::Vec3 delta = target - start;
    const float horiz = std::sqrt(delta.x * delta.x + delta.z * delta.z);
    float t = std::max(0.25f, horiz / std::max(1.0f, kImpSpitSpeed * 0.9f));
    t = std::min(t, 1.25f);

    Projectile spit;
    spit.position = start;
    spit.velocity = {delta.x / t, (delta.y + 0.5f * kImpSpitGravity * t * t) / t, delta.z / t};
    spit.lifetime = t + 0.6f;
    spit.radius = 0.22f;
    spit.damage = kImpSpitDamage;
    spit.gravity = kImpSpitGravity;
    spit.owner = ProjectileOwner::Imp;
    projectiles_.push_back(spit);
    sounds_.playAt(Sfx::ImpSpit, start);
}

void GameApp::updateImpAiOne(ImpEnemy& imp, float dt) {
    if (!imp.alive) {
        return;
    }

    if (imp.hitFlashTimer > 0.0f) {
        imp.hitFlashTimer = std::max(0.0f, imp.hitFlashTimer - dt);
    }
    if (imp.windupFlashTimer > 0.0f) {
        imp.windupFlashTimer = std::max(0.0f, imp.windupFlashTimer - dt);
    }
    if (imp.riseTimer > 0.0f) {
        imp.riseTimer = std::max(0.0f, imp.riseTimer - dt);
        return; // still climbing out of the ink
    }
    if (imp.attackCooldown > 0.0f) {
        imp.attackCooldown = std::max(0.0f, imp.attackCooldown - dt);
    }

    const nu::Vec3 playerPos = character().position();
    const float dist = flatDistance(imp.position, playerPos);
    const float moveMul = impMoveMultiplier(imp);

    if (!imp.aggroed && dist <= imp.aggroRadius) {
        imp.aggroed = true;
        imp.ai = ImpAiState::Aggro;
    }

    if (imp.windingUp) {
        imp.windupTimer -= dt;
        if (imp.windupTimer <= 0.0f) {
            imp.windingUp = false;
            imp.windupTimer = 0.0f;
            spawnImpSpit(imp);
            imp.attackCooldown = kImpAttackInterval;
        }
        return;
    }

    if (imp.ai == ImpAiState::Roam) {
        imp.roamRetargetTimer -= dt;
        if (imp.roamRetargetTimer <= 0.0f || flatDistance(imp.position, imp.roamTarget) < 0.4f) {
            pickImpRoamTarget(imp);
        }
        imp.position += flatDir(imp.position, imp.roamTarget) * (kImpRoamSpeed * moveMul * dt);
        keepImpOnGround(imp);
        return;
    }

    const float rangeError = dist - kImpDesiredRange;
    if (std::abs(rangeError) > 0.35f) {
        const nu::Vec3 toward = flatDir(imp.position, playerPos);
        const nu::Vec3 moveDir = rangeError > 0.0f ? toward : -toward;
        const float speed = rangeError > 0.0f ? kImpChaseSpeed : kImpRetreatSpeed;
        imp.position += moveDir * (speed * moveMul * dt);
        keepImpOnGround(imp);
    }

    if (dist <= kImpAttackRange && imp.attackCooldown <= 0.0f) {
        beginImpWindup(imp);
    }
}

void GameApp::updateImpAi(float dt) {
    for (ImpEnemy& imp : imps_) {
        updateImpAiOne(imp, dt);
    }
}

void GameApp::updateCombat(float dt) {
    if (player_.fireCooldown > 0.0f) {
        player_.fireCooldown = std::max(0.0f, player_.fireCooldown - dt);
    }
    if (player_.meleeCooldown > 0.0f) {
        player_.meleeCooldown = std::max(0.0f, player_.meleeCooldown - dt);
    }
    if (player_.dashCooldown > 0.0f) {
        player_.dashCooldown = std::max(0.0f, player_.dashCooldown - dt);
    }
    if (player_.barrierCooldown > 0.0f) {
        player_.barrierCooldown = std::max(0.0f, player_.barrierCooldown - dt);
    }
    if (player_.ultCooldown > 0.0f) {
        player_.ultCooldown = std::max(0.0f, player_.ultCooldown - dt);
    }
    if (player_.dashSpeedTimer > 0.0f) {
        player_.dashSpeedTimer = std::max(0.0f, player_.dashSpeedTimer - dt);
    }
    if (player_.barrierTimer > 0.0f) {
        const bool wasActive = barrierActive();
        player_.barrierTimer = std::max(0.0f, player_.barrierTimer - dt);
        if (wasActive && (player_.barrierTimer <= 0.0f || player_.barrierHp <= 0.0f)) {
            sounds_.play(Sfx::BarrierBreak, player_.barrierHp <= 0.0f ? 1.0f : 0.45f); // softer when it just runs out
            player_.barrierTimer = 0.0f;
            player_.barrierHp = 0.0f;
            onBarrierExpired();
        }
    }
    if (player_.ultTimer > 0.0f) {
        player_.ultTimer = std::max(0.0f, player_.ultTimer - dt);
    }
    if (player_.damageFlash > 0.0f) {
        player_.damageFlash = std::max(0.0f, player_.damageFlash - dt);
    }
    hurtSoundCooldown_ = std::max(0.0f, hurtSoundCooldown_ - dt);

    if (player_.reloading) {
        player_.reloadTimer -= dt;
        if (player_.reloadTimer <= 0.0f) {
            player_.reloading = false;
            player_.reloadTimer = 0.0f;
            sounds_.play(Sfx::ReloadDone);
        }
    }

    if (freeCameraMode_) {
        return;
    }

    if (abilityInputLockout_ > 0.0f) {
        abilityInputLockout_ = std::max(0.0f, abilityInputLockout_ - dt);
        return;
    }
    if (requireFireRelease_ && !input().mouseDown(nu::MouseButton::Left)) {
        requireFireRelease_ = false;
    }
    if (input().mouseDown(nu::MouseButton::Left) && !requireFireRelease_) {
        tryFireProjectile();
    }
    if (input().mousePressed(nu::MouseButton::Left) && player_.reloading) {
        sounds_.play(Sfx::EmptyClick);
    }
    if (input().keyPressed(nu::Key::Q)) {
        tryMeleeAttack();
    }
    if (input().keyPressed(nu::Key::LeftShift)) {
        tryDash();
    }
    if (input().keyPressed(nu::Key::E)) {
        tryBarrier();
    }
    if (input().keyPressed(nu::Key::Space)) {
        tryUltimate();
    }
    if (input().keyPressed(nu::Key::R)) {
        tryReload();
    }
}

void GameApp::updateProjectiles(float dt) {
    for (Projectile& proj : projectiles_) {
        if (proj.lifetime <= 0.0f) {
            continue;
        }

        if (proj.gravity > 0.0f) {
            proj.velocity.y -= proj.gravity * dt;
        }
        proj.position += proj.velocity * dt;
        proj.lifetime -= dt;

        if (proj.owner == ProjectileOwner::Player) {
            proj.trailEmitTimer -= dt;
            if (proj.trailEmitTimer <= 0.0f) {
                TrailParticle p;
                p.position = proj.position;
                p.scale = 0.12f + 0.06f * std::uniform_real_distribution<float>(0.0f, 1.0f)(rng_);
                trailParticles_.push_back(p);
                proj.trailEmitTimer = 0.028f;
            }
            for (ImpEnemy& imp : imps_) {
                if (!imp.alive || imp.riseTimer > 0.0f) {
                    continue;
                }
                if (pointHitsCapsule(proj.position, imp.position, kImpRadius, kImpHalfHeight, proj.radius)) {
                    damageImp(imp, proj.damage, proj.position, proj.appliesBurn);
                    triggerHitFeel(proj.appliesBurn);
                    // Hit confirm: non-positional so it never fades out with camera distance.
                    sounds_.play(Sfx::FireballHit);
                    proj.lifetime = 0.0f;
                    break;
                }
            }
        } else if (pointHitsCapsule(proj.position, character().position() - nu::Vec3{0.0f, kPlayerFootOffset, 0.0f},
                                    kPlayerCapsuleRadius * 0.9f, kPlayerFootOffset, proj.radius)) {
            if (barrierActive()) {
                player_.barrierHp -= proj.damage;
                if (player_.barrierHp <= 0.0f) {
                    player_.barrierHp = 0.0f;
                    player_.barrierTimer = 0.0f;
                    sounds_.play(Sfx::BarrierBreak);
                    onBarrierExpired();
                } else {
                    sounds_.play(Sfx::BarrierHit);
                }
            } else {
                damagePlayer(proj.damage, proj.position);
            }
            proj.lifetime = 0.0f;
        }

        if (proj.position.y < -1.0f) {
            proj.lifetime = 0.0f;
        }
    }

    projectiles_.erase(std::remove_if(projectiles_.begin(), projectiles_.end(),
                                      [](const Projectile& p) { return p.lifetime <= 0.0f; }),
                       projectiles_.end());
}

void GameApp::updateZonesAndBurns(float dt) {
    for (ScorchZone& z : scorchZones_) {
        z.remaining -= dt;
    }
    scorchZones_.erase(std::remove_if(scorchZones_.begin(), scorchZones_.end(),
                                      [](const ScorchZone& z) { return z.remaining <= 0.0f; }),
                       scorchZones_.end());

    for (ImpEnemy& imp : imps_) {
        if (!imp.alive || imp.riseTimer > 0.0f) {
            continue;
        }
        if (impMoveMultiplier(imp) < 1.0f) {
            imp.scorchDpsAccum += dt;
            if (imp.scorchDpsAccum >= kScorchTickInterval) {
                const float ticks = std::floor(imp.scorchDpsAccum / kScorchTickInterval);
                imp.scorchDpsAccum -= ticks * kScorchTickInterval;
                damageImp(imp, ticks * kScorchDps * kScorchTickInterval, imp.position + nu::Vec3{0.0f, 1.0f, 0.0f});
            }
        } else {
            imp.scorchDpsAccum = 0.0f;
        }

        if (!imp.burnStacks.empty()) {
            float burnDamage = 0.0f;
            for (float& stack : imp.burnStacks) {
                burnDamage += kBurnDps * dt;
                stack -= dt;
            }
            imp.burnStacks.erase(std::remove_if(imp.burnStacks.begin(), imp.burnStacks.end(),
                                                [](float t) { return t <= 0.0f; }),
                                 imp.burnStacks.end());
            imp.burnDpsAccum += burnDamage;
            const float tickDamage = kBurnDps * kBurnTickInterval;
            if (imp.burnDpsAccum >= tickDamage) {
                const float ticks = std::floor(imp.burnDpsAccum / tickDamage);
                imp.burnDpsAccum -= ticks * tickDamage;
                damageImp(imp, ticks * tickDamage, imp.position + nu::Vec3{0.0f, 1.4f, 0.0f});
            }
        } else {
            imp.burnDpsAccum = 0.0f;
        }
    }
}

void GameApp::updateVfx(float dt) {
    for (TrailParticle& p : trailParticles_) {
        p.age += dt;
        p.position.y += 0.35f * dt;
    }
    trailParticles_.erase(std::remove_if(trailParticles_.begin(), trailParticles_.end(),
                                         [](const TrailParticle& p) { return p.age >= p.lifetime; }),
                          trailParticles_.end());

    for (MeleeSlashVfx& s : meleeVfx_) {
        s.age += dt;
    }
    meleeVfx_.erase(std::remove_if(meleeVfx_.begin(), meleeVfx_.end(),
                                   [](const MeleeSlashVfx& s) { return s.age >= s.lifetime; }),
                    meleeVfx_.end());
}

void GameApp::updateDamageNumbers(float dt) {
    for (DamageNumber& dn : damageNumbers_) {
        dn.age += dt;
        dn.worldPos.y += 1.2f * dt;
    }
    damageNumbers_.erase(std::remove_if(damageNumbers_.begin(), damageNumbers_.end(),
                                        [](const DamageNumber& d) { return d.age >= d.lifetime; }),
                         damageNumbers_.end());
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

bool GameApp::screenToGround(float screenX, float screenY, nu::Vec3& out) {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float ndcX = ((screenX - viewport->Pos.x) / viewport->Size.x) * 2.0f - 1.0f;
    const float ndcY = 1.0f - ((screenY - viewport->Pos.y) / viewport->Size.y) * 2.0f;
    const nu::Mat4 inv = glm::inverse(camera().viewProjection());
    auto unproject = [&](float z) {
        nu::Vec4 clip{ndcX, ndcY, z, 1.0f};
        nu::Vec4 world = inv * clip;
        if (std::abs(world.w) < 1.0e-5f) {
            return nu::Vec3{0.0f};
        }
        world /= world.w;
        return nu::Vec3{world.x, world.y, world.z};
    };
    const nu::Vec3 nearPt = unproject(-1.0f);
    const nu::Vec3 farPt = unproject(1.0f);
    const nu::Vec3 dir = farPt - nearPt;
    if (std::abs(dir.y) < 1.0e-5f) {
        return false;
    }
    const float t = -nearPt.y / dir.y;
    if (t < 0.0f || t > 1.0f) {
        return false;
    }
    out = nearPt + dir * t;
    return true;
}

void GameApp::updateMapEditor(float dt) {
    (void)dt;
    if (ImGui::GetIO().WantCaptureMouse) {
        editorDragging_ = false;
        return;
    }

    const nu::Vec2 mouse = input().mousePosition();
    nu::Vec3 ground{};
    const bool hitGround = screenToGround(mouse.x, mouse.y, ground);

    if (input().mousePressed(nu::MouseButton::Left) && hitGround) {
        float best = 2.2f;
        int bestSel = -3;
        if (flatDistance(ground, arenaMap_.spawnPoint) < best) {
            best = flatDistance(ground, arenaMap_.spawnPoint);
            bestSel = -2;
        }
        if (flatDistance(ground, arenaMap_.nextLevelPoint) < best) {
            best = flatDistance(ground, arenaMap_.nextLevelPoint);
            bestSel = -1;
        }
        for (int i = 0; i < static_cast<int>(arenaMap_.objects.size()); ++i) {
            const float d = flatDistance(ground, arenaMap_.objects[static_cast<size_t>(i)].position);
            if (d < best) {
                best = d;
                bestSel = i;
            }
        }
        editorSelection_ = bestSel;
        editorDragging_ = bestSel != -3;
    }

    if (!input().mouseDown(nu::MouseButton::Left)) {
        editorDragging_ = false;
    }

    if (editorDragging_ && hitGround) {
        ground.y = 0.0f;
        if (editorSelection_ == -2) {
            arenaMap_.spawnPoint = {ground.x, 2.0f, ground.z};
        } else if (editorSelection_ == -1) {
            arenaMap_.nextLevelPoint = {ground.x, 0.05f, ground.z};
        } else if (editorSelection_ >= 0 &&
                   editorSelection_ < static_cast<int>(arenaMap_.objects.size())) {
            MapObject& obj = arenaMap_.objects[static_cast<size_t>(editorSelection_)];
            if (obj.kind == MapObjectKind::InkPool) {
                ground.y = 0.05f;
            }
            obj.position = ground;
        }
    }

}

void GameApp::onFixedUpdate(float dt) {
    updateHitFeel(dt);

    if (input().consumeKeyPressed(nu::Key::F11)) {
        settings_.fullscreen = !settings_.fullscreen;
        window().setFullscreen(settings_.fullscreen);
        saveSettings(settings_);
    }
    if (screen_ == AppScreen::Playing && input().consumeKeyPressed(nu::Key::Tab)) {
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
    updateImpAi(dt);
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

void GameApp::drawMainMenu() {
    switch (ui::drawMainMenu(gui(), menuTime_)) {
    case ui::MainMenuAction::Play:
        startIntro(); // a new run opens on the shore; death -> retry goes straight back in
        break;
    case ui::MainMenuAction::Settings:
        openSettings(AppScreen::MainMenu);
        break;
    case ui::MainMenuAction::MapEditor:
        enterMapEditor();
        break;
    case ui::MainMenuAction::Quit:
        requestQuit();
        break;
    case ui::MainMenuAction::None:
        break;
    }
}

void GameApp::drawPauseMenu() {
    switch (ui::drawPauseMenu(gui())) {
    case ui::PauseAction::Resume:
        resumeGame();
        break;
    case ui::PauseAction::Settings:
        openSettings(AppScreen::Paused);
        break;
    case ui::PauseAction::MainMenu:
        enterMainMenu();
        break;
    case ui::PauseAction::None:
        break;
    }
}

void GameApp::drawDeathMenu() {
    switch (ui::drawDeathMenu(gui(), screenTime_)) {
    case ui::DeathAction::Retry:
        startPlay();
        break;
    case ui::DeathAction::MainMenu:
        enterMainMenu();
        break;
    case ui::DeathAction::None:
        break;
    }
}

void GameApp::drawSettingsMenu() {
    const ui::SettingsResult result =
        ui::drawSettingsMenu(settings_, settingsTab_, gui(), settingsReturn_ == AppScreen::Paused);
    if (result.volumeChanged) {
        applyVolumes();
    }
    if (result.sensitivityChanged) {
        input().setLookSensitivity(settings_.mouseSensitivity);
    }
    if (result.scaleChanged) {
        ui::applyStyle(gui());
    }
    if (result.fullscreenChanged) {
        window().setFullscreen(settings_.fullscreen);
    }
    if (result.back) {
        closeSettings();
    }
}

void GameApp::drawMapEditorUi() {
    const float s = gui();
    ImGui::SetNextWindowPos(ImVec2{16.0f * s, 16.0f * s}, ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2{360.0f * s, 700.0f * s}, ImGuiCond_Always);
    ImGui::Begin("##MapEditor", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PushFont(ui::fonts().heading, 0.0f);
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ui::col::kBronze), "MAP EDITOR");
    ImGui::PopFont();
    ImGui::TextDisabled("WASD/QE move - RMB look - LMB drag");
    ImGui::Separator();

    struct AddEntry {
        const char* label;
        MapObjectKind kind;
    };
    constexpr AddEntry kAdd[] = {
        {"Imp", MapObjectKind::Imp},       {"Ink Pool", MapObjectKind::InkPool}, {"Ruin", MapObjectKind::Ruin},
        {"Pillar", MapObjectKind::Pillar}, {"Arch", MapObjectKind::Arch},        {"Brazier", MapObjectKind::Brazier},
        {"Bones", MapObjectKind::Bones},   {"Urn", MapObjectKind::Urn},          {"Cage", MapObjectKind::Cage},
    };
    ImGui::TextDisabled("Add at camera");
    const float cellW = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * 2.0f) / 3.0f;
    for (size_t i = 0; i < std::size(kAdd); ++i) {
        if (i % 3 != 0) {
            ImGui::SameLine();
        }
        if (ImGui::Button(kAdd[i].label, ImVec2{cellW, 0.0f})) {
            MapObject obj{};
            obj.kind = kAdd[i].kind;
            obj.position = camera().position();
            obj.position.y = obj.kind == MapObjectKind::InkPool ? 0.05f : 0.0f;
            obj.aggroRadius = 16.0f;
            obj.radius = obj.kind == MapObjectKind::InkPool ? 1.5f : 1.0f;
            arenaMap_.objects.push_back(obj);
            editorSelection_ = static_cast<int>(arenaMap_.objects.size()) - 1;
        }
    }

    ImGui::Dummy(ImVec2{0.0f, 8.0f * s});
    if (editorSelection_ == -2) {
        ImGui::TextUnformatted("Selected: Spawn (locked)");
    } else if (editorSelection_ == -1) {
        ImGui::TextUnformatted("Selected: Next Level (locked)");
    } else if (editorSelection_ >= 0 && editorSelection_ < static_cast<int>(arenaMap_.objects.size())) {
        MapObject& obj = arenaMap_.objects[static_cast<size_t>(editorSelection_)];
        ImGui::Text("Selected: %s", mapObjectKindName(obj.kind));
        if (obj.kind == MapObjectKind::Imp) {
            ImGui::SliderFloat("Aggro radius", &obj.aggroRadius, 4.0f, 40.0f, "%.1f");
        }
        if (obj.kind == MapObjectKind::InkPool) {
            ImGui::SliderFloat("Pool radius", &obj.radius, 0.8f, 4.0f, "%.1f");
        }
        if (isPropKind(obj.kind)) {
            ImGui::SliderFloat("Yaw", &obj.yaw, -180.0f, 180.0f, "%.0f deg");
            ImGui::SliderFloat("Scale", &obj.scale, 0.5f, 2.0f, "%.2f");
            ImGui::SliderInt("Variant", &obj.variant, 0, 2);
        }
        if (ImGui::Button("Delete selected", ImVec2{-1.0f, 0.0f})) {
            arenaMap_.objects.erase(arenaMap_.objects.begin() + editorSelection_);
            editorSelection_ = -3;
        }
    } else {
        ImGui::TextDisabled("Nothing selected");
    }

    ImGui::Dummy(ImVec2{0.0f, 8.0f * s});
    ImGui::TextDisabled("Ink waves (after the placed Imps)");
    for (size_t i = 0; i < arenaMap_.waves.size(); ++i) {
        char label[24];
        std::snprintf(label, sizeof(label), "Wave %zu Imps", i + 2);
        ImGui::SliderInt(label, &arenaMap_.waves[i], 1, 8);
    }
    const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    if (ImGui::Button("+ Wave", ImVec2{half, 0.0f}) && arenaMap_.waves.size() < 6) {
        arenaMap_.waves.push_back(3);
    }
    ImGui::SameLine();
    if (ImGui::Button("- Wave", ImVec2{half, 0.0f}) && !arenaMap_.waves.empty()) {
        arenaMap_.waves.pop_back();
    }

    ImGui::Dummy(ImVec2{0.0f, 12.0f * s});
    if (ImGui::Button("Save", ImVec2{-1.0f, 0.0f})) {
        saveArenaMap(arenaMapPath(), arenaMap_);
    }
    if (ImGui::Button("Back to Menu", ImVec2{-1.0f, 0.0f})) {
        leaveMapEditor(true);
    }
    ImGui::End();
}

void GameApp::drawSkillTreePanel() {
    if (!skillTreeOpen_) {
        return;
    }
    const float s = gui();
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    const ImVec2 vpMax{viewport->WorkPos.x + viewport->WorkSize.x, viewport->WorkPos.y + viewport->WorkSize.y};
    bg->AddRectFilled(viewport->WorkPos, vpMax, IM_COL32(4, 3, 4, 150));

    const ImVec2 size{620.0f * s, 540.0f * s};
    const ImVec2 min{viewport->WorkPos.x + (viewport->WorkSize.x - size.x) * 0.5f,
                     viewport->WorkPos.y + (viewport->WorkSize.y - size.y) * 0.5f};
    const ImVec2 max{min.x + size.x, min.y + size.y};
    ImGui::SetNextWindowPos(min, ImGuiCond_Always);
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    ImGui::Begin("##SkillTree", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBackground);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ui::framedPanel(dl, min, max, s);
    const float cx = min.x + size.x * 0.5f;
    ui::textCentered(dl, ui::fonts().heading, 28.0f * s, cx, min.y + 22.0f * s, ui::col::kBone, "SKILL TREE", 1.5f);
    char wallet[64];
    std::snprintf(wallet, sizeof(wallet), "%d NOX    %d PURE NOX", nox_, pureNox_);
    ui::textCentered(dl, ui::fonts().semibold, 14.0f * s, cx, min.y + 62.0f * s, ui::col::kBoneDim, wallet);
    ui::ornamentRule(dl, ImVec2{cx, min.y + 88.0f * s}, size.x * 0.55f, ui::col::kBronze, s);

    const float top = min.y + 110.0f * s;
    const float h = size.y - 110.0f * s - 80.0f * s;
    const float w = size.x;
    const ImVec2 start{min.x + w * 0.5f, top + h * 0.86f};
    const ImVec2 minor1{min.x + w * 0.28f, top + h * 0.52f};
    const ImVec2 minor2{min.x + w * 0.72f, top + h * 0.52f};
    const ImVec2 major1{min.x + w * 0.28f, top + h * 0.16f};
    const ImVec2 major2{min.x + w * 0.72f, top + h * 0.16f};

    auto link = [&](ImVec2 a, ImVec2 b, bool unlocked) {
        if (unlocked) {
            dl->AddLine(a, b, ui::withAlpha(ui::col::kEmberDeep, 0.35f), 8.0f * s);
        }
        dl->AddLine(a, b, unlocked ? ui::col::kEmber : IM_COL32(70, 62, 58, 220), 2.5f * s);
    };
    link(start, minor1, skills_.minorDashSteer);
    link(start, minor2, skills_.minorBarrierReload);
    link(minor1, major1, skills_.majorDashSpeed);
    link(minor2, major2, skills_.majorBarrierNova);

    struct Node {
        ImVec2 pos;
        const char* title;
        const char* cost;
        bool pure;
        const char* desc;
        bool owned;
        bool available;
        int id;
    };
    const Node nodes[] = {
        {start, "ORIGIN", "", false, "", true, false, 0},
        {minor1, "DIRECTIONAL\nDASH", "2", false, "Dash follows your movement input.", skills_.minorDashSteer,
         !skills_.minorDashSteer && nox_ >= kMinorSkillCost, 1},
        {minor2, "BARRIER\nRELOAD", "2", false, "When the barrier ends, your clip refills instantly.",
         skills_.minorBarrierReload, !skills_.minorBarrierReload && nox_ >= kMinorSkillCost, 2},
        {major1, "DASH\nMOMENTUM", "5", true, "+50% move speed for 2s after dashing.", skills_.majorDashSpeed,
         skills_.minorDashSteer && !skills_.majorDashSpeed && pureNox_ >= kMajorSkillCost, 3},
        {major2, "BARRIER\nNOVA", "5", true, "When the barrier ends it erupts: 50 damage and knockback nearby.",
         skills_.majorBarrierNova, skills_.minorBarrierReload && !skills_.majorBarrierNova && pureNox_ >= kMajorSkillCost,
         4},
    };

    const float nodeR = 44.0f * s;
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const float t = static_cast<float>(ImGui::GetTime());
    for (const Node& n : nodes) {
        const float dx = mouse.x - n.pos.x;
        const float dy = mouse.y - n.pos.y;
        const bool hovered = dx * dx + dy * dy <= nodeR * nodeR;

        ImU32 fill = IM_COL32(18, 14, 14, 245);
        ImU32 border = IM_COL32(84, 74, 68, 230);
        ImU32 label = ui::col::kBoneDim;
        if (n.owned) {
            dl->AddCircleFilled(n.pos, nodeR * 1.35f, ui::withAlpha(ui::col::kEmberDeep, 0.18f), 40);
            fill = IM_COL32(70, 30, 14, 250);
            border = ui::col::kEmber;
            label = ui::col::kBone;
        } else if (n.available) {
            const float p = 0.5f + 0.5f * std::sin(t * 4.0f);
            fill = IM_COL32(40, 28, 20, 250);
            border = ui::lerpColor(ui::col::kBronze, ui::col::kGold, p);
            label = ui::col::kBone;
        }
        if (hovered && n.id > 0) {
            border = ui::lerpColor(border, IM_COL32(255, 255, 255, 255), 0.3f);
        }
        dl->AddCircleFilled(n.pos, nodeR, fill, 40);
        dl->AddCircle(n.pos, nodeR, border, 40, 2.0f * s);
        dl->AddCircle(n.pos, nodeR - 5.0f * s, ui::withAlpha(border, 0.35f), 40, 1.0f);

        // Multi-line title.
        char lineBuf[64];
        const char* p = n.title;
        const float lineSize = 13.0f * s;
        int lines = 1;
        for (const char* q = n.title; *q; ++q) {
            lines += *q == '\n' ? 1 : 0;
        }
        float lineY = n.pos.y - (static_cast<float>(lines) * lineSize * 1.15f) * 0.5f - (n.cost[0] ? 6.0f * s : 0.0f);
        while (*p) {
            int li = 0;
            while (*p && *p != '\n' && li < 63) {
                lineBuf[li++] = *p++;
            }
            lineBuf[li] = '\0';
            if (*p == '\n') {
                ++p;
            }
            ui::textCentered(dl, ui::fonts().heading, lineSize, n.pos.x, lineY, label, lineBuf);
            lineY += lineSize * 1.15f;
        }
        if (n.cost[0] != '\0' && !n.owned) {
            const ImU32 gem = n.pure ? ui::col::kGold : ui::col::kInk;
            const ImVec2 cs = ui::textSize(ui::fonts().semibold, 12.0f * s, n.cost);
            const float y = n.pos.y + 14.0f * s;
            ui::diamond(dl, ImVec2{n.pos.x - cs.x * 0.5f - 5.0f * s, y + cs.y * 0.5f}, 4.5f * s, gem);
            ui::text(dl, ui::fonts().semibold, 12.0f * s, ImVec2{n.pos.x - cs.x * 0.5f + 3.0f * s, y}, ui::col::kBone,
                     n.cost);
        }

        if (hovered && n.desc[0] != '\0') {
            ImGui::BeginTooltip();
            ImGui::PushTextWrapPos(ImGui::GetFontSize() * 18.0f);
            ImGui::TextUnformatted(n.desc);
            if (!n.owned) {
                ImGui::TextDisabled("%s %s", n.cost, n.pure ? "Pure Nox" : "Nox");
            }
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
        }
        if (n.id > 0 && n.available && hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            tryUnlockSkill(n.id);
        }
    }

    ImGui::SetCursorScreenPos(ImVec2{cx - 120.0f * s, max.y - 66.0f * s});
    if (ui::menuButton("CLOSE", 20.0f * s, 240.0f * s, s, false)) {
        closeSkillTree();
    }
    ImGui::End();
}

ui::HudModel GameApp::buildHudModel() {
    ui::HudModel m;
    m.hp = player_.hp;
    m.maxHp = player_.maxHp;
    m.barrierPct = barrierActive() ? player_.barrierHp / (player_.maxHp * 0.5f) : 0.0f;
    m.clipSize = player_.clipSize;
    m.shotsLeft = player_.clipSize - player_.shotsInClip;
    m.reloading = player_.reloading;
    m.reloadProgress = player_.reloading
                           ? 1.0f - std::clamp(player_.reloadTimer / currentReloadDuration(), 0.0f, 1.0f)
                           : 0.0f;

    const auto icon = [&](size_t i, ui::AbilitySlot& slot) {
        if (abilityIcons_[i].descriptor) {
            slot.icon = texRef(abilityIcons_[i].descriptor);
            slot.hasIcon = true;
        }
    };
    ui::AbilitySlot& melee = m.abilities[0];
    melee.key = "Q";
    melee.cooldown = player_.meleeCooldown;
    melee.cooldownMax = player_.meleeCooldownDuration;
    icon(0, melee);
    ui::AbilitySlot& dash = m.abilities[1];
    dash.key = "SHIFT";
    dash.cooldown = player_.dashCooldown;
    dash.cooldownMax = player_.dashCooldownDuration;
    icon(1, dash);
    ui::AbilitySlot& barrier = m.abilities[2];
    barrier.key = "E";
    barrier.cooldown = player_.barrierCooldown;
    barrier.cooldownMax = player_.barrierCooldownDuration;
    barrier.active = barrierActive() ? player_.barrierTimer : 0.0f;
    barrier.activeMax = kBarrierDuration;
    icon(2, barrier);
    ui::AbilitySlot& ult = m.abilities[3];
    ult.key = "SPACE";
    ult.cooldown = player_.ultCooldown;
    ult.cooldownMax = player_.ultCooldownDuration;
    ult.active = player_.ultTimer;
    ult.activeMax = kUltDuration;
    icon(3, ult);

    m.nox = nox_;
    m.pureNox = pureNox_;
    m.skillTreeOpen = skillTreeOpen_;
    const float interval = currentFireInterval();
    m.fireSpread = interval > 0.0f ? std::clamp(player_.fireCooldown / interval, 0.0f, 1.0f) : 0.0f;
    m.hitMarker = std::clamp(hitMarker_, 0.0f, 1.0f);
    m.damageFlash = std::clamp(player_.damageFlash / 0.45f, 0.0f, 1.0f);
    m.slowed = screen_ == AppScreen::Playing && playerInInkPool();
    m.fps = fps();
    m.wave = encounter_.wave + 1;
    m.waveCount = waveCount();
    m.inkStirring = encounter_.phase == EncounterPhase::InkStirring;
    m.arenaCleared = encounter_.phase == EncounterPhase::Cleared;
    if (encounter_.bannerTimer > 0.0f && encounter_.banner != nullptr) {
        m.banner = encounter_.banner;
        m.bannerSub = encounter_.bannerSub;
        const float shown = encounter_.bannerDuration - encounter_.bannerTimer;
        m.bannerAlpha = std::clamp(std::min(shown / 0.4f, encounter_.bannerTimer / 0.8f), 0.0f, 1.0f);
    }

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    for (const ImpEnemy& imp : imps_) {
        if (!imp.alive) {
            continue;
        }
        ++m.enemiesAlive;
        if (imp.riseTimer > 0.0f) {
            continue; // no bar until it is out of the ink
        }
        nu::Vec2 screen{};
        if (!projectWorldToScreen(camera(), imp.position + nu::Vec3{0.0f, 2.05f, 0.0f}, viewport->Size.x,
                                  viewport->Size.y, screen)) {
            continue;
        }
        ui::EnemyMarker marker;
        marker.screen = ImVec2{screen.x + viewport->Pos.x, screen.y + viewport->Pos.y};
        marker.hpPct = imp.maxHp > 0.0f ? imp.hp / imp.maxHp : 0.0f;
        marker.aggroed = imp.aggroed;
        marker.windingUp = imp.windingUp;
        m.enemies.push_back(marker);
    }
    if (settings_.showDamageNumbers) {
        for (const DamageNumber& dn : damageNumbers_) {
            nu::Vec2 screen{};
            if (!projectWorldToScreen(camera(), dn.worldPos, viewport->Size.x, viewport->Size.y, screen)) {
                continue;
            }
            ui::DamagePopup popup;
            popup.screen = ImVec2{screen.x + viewport->Pos.x, screen.y + viewport->Pos.y};
            popup.amount = dn.amount;
            popup.age = dn.age;
            popup.lifetime = dn.lifetime;
            m.popups.push_back(popup);
        }
    }
    return m;
}

void GameApp::drawGameplayHud() {
    hud_.draw(buildHudModel(), gui());
    drawSkillTreePanel();
}

void GameApp::updateMenuCamera(float dt) {
    const bool menuBackdrop =
        screen_ == AppScreen::MainMenu || (screen_ == AppScreen::Settings && settingsReturn_ == AppScreen::MainMenu);
    if (!menuBackdrop) {
        return;
    }
    // Slow orbit around the arena centre as a living backdrop.
    const float angle = menuTime_ * 0.06f + 0.9f;
    const nu::Vec3 focus{0.0f, 1.0f, 0.0f};
    const nu::Vec3 eye{focus.x + std::cos(angle) * 27.0f, 12.0f, focus.z + std::sin(angle) * 27.0f};
    const nu::Vec3 dir = glm::normalize(focus - eye);
    camera().setMode(nu::CameraMode::Free);
    camera().setPosition(eye);
    camera().yaw = glm::degrees(std::atan2(dir.z, dir.x));
    camera().pitch = glm::degrees(std::asin(dir.y));
    camera().update();
    (void)dt;
}

void GameApp::updateScreenTransition() {
    if (screen_ == lastScreen_) {
        return;
    }
    const auto isMenuLike = [](AppScreen sc) { return sc == AppScreen::MainMenu || sc == AppScreen::MapEditor; };
    // Fade on scene changes (menu <-> play/editor, death -> retry); overlays like pause/settings pop in instantly.
    if (isMenuLike(screen_) || isMenuLike(lastScreen_) ||
        (lastScreen_ == AppScreen::Death && screen_ == AppScreen::Playing)) {
        if (!(lastScreen_ == AppScreen::MainMenu && screen_ == AppScreen::Settings) &&
            !(lastScreen_ == AppScreen::Settings && screen_ == AppScreen::MainMenu)) {
            screenFade_ = 1.0f;
        }
    }
    if (screen_ == AppScreen::Playing && lastScreen_ != AppScreen::Paused && lastScreen_ != AppScreen::Settings) {
        hud_.reset();
    }
    screenTime_ = 0.0f;
    lastScreen_ = screen_;
}

void GameApp::drawBarrierAura(nu::RenderScene& scene) {
    if (!barrierActive()) {
        return;
    }
    nu::DrawItem shell;
    shell.mesh = &playerMesh_;
    shell.transform = glm::translate(nu::Mat4{1.0f}, character().position()) *
                      glm::scale(nu::Mat4{1.0f}, nu::Vec3{1.35f, 1.35f, 1.35f});
    const float pulse = 0.55f + 0.25f * std::sin(static_cast<float>(ImGui::GetTime()) * 8.0f);
    shell.material.baseColor = {0.95f, 0.45f, 0.12f, 0.35f};
    shell.material.emissive = {pulse * 1.4f, pulse * 0.45f, 0.08f, 1.0f};
    shell.material.roughness = 0.2f;
    shell.material.rim = {0.0f, 0.0f, 0.0f, 1.0f}; // edge-only glow (dome outline)
    shell.blend = nu::BlendMode::Additive;
    shell.castShadow = false;
    scene.draws.push_back(shell);
    scene.pointLights.push_back({character().position() + nu::Vec3{0.0f, 0.8f, 0.0f}, 5.0f,
                                 {1.0f, 0.5f, 0.15f}, 3.0f * pulse});
}

void GameApp::drawScorchZones(nu::RenderScene& scene) {
    int index = 0;
    for (const ScorchZone& z : scorchZones_) {
        const float t = std::clamp(z.remaining / kScorchDuration, 0.0f, 1.0f);
        nu::DrawItem patch;
        patch.mesh = &projectileMesh_;
        patch.transform = glm::translate(nu::Mat4{1.0f}, z.position) *
                          glm::scale(nu::Mat4{1.0f}, nu::Vec3{z.radius * 1.6f, 0.05f, z.radius * 1.6f});
        patch.material.baseColor = {0.35f, 0.08f, 0.04f, 1.0f};
        patch.material.emissive = {2.6f * t, 0.7f * t, 0.12f * t, 1.0f};
        patch.castShadow = false;
        scene.draws.push_back(patch);
        if (index++ % 3 == 0) { // a dash leaves 9 patches; light every third to save the light budget
            scene.pointLights.push_back({z.position + nu::Vec3{0.0f, 0.6f, 0.0f}, z.radius * 3.5f,
                                         {1.0f, 0.42f, 0.12f}, 3.5f * t});
        }
    }
}

void GameApp::drawMapObjects(nu::RenderScene& scene, bool editorView) {
    const SceneryMeshes scenery = sceneryMeshes();
    const float time = static_cast<float>(ImGui::GetTime());
    for (size_t i = 0; i < arenaMap_.objects.size(); ++i) {
        const MapObject& obj = arenaMap_.objects[i];
        const bool selected = editorView && editorSelection_ == static_cast<int>(i);
        if (obj.kind == MapObjectKind::InkPool) {
            // A sunken stone basin (as in the Arena I reference): a broken curb of dressed blocks
            // around still ink that sits above the paving.
            nu::DrawItem pool;
            pool.mesh = &cylinderMesh_;
            pool.transform = glm::translate(nu::Mat4{1.0f}, nu::Vec3{obj.position.x, 0.1f, obj.position.z}) *
                             glm::scale(nu::Mat4{1.0f}, nu::Vec3{obj.radius * 2.0f, 0.1f, obj.radius * 2.0f});
            const int seed = procgen::seedFrom(obj.position);
            const float curbRadius = obj.radius + 0.22f;
            const int blocks = std::max(10, static_cast<int>(curbRadius * 6.2831853f / 0.9f));
            for (int b = 0; b < blocks; ++b) {
                if (procgen::hash01(seed + b, 71) < 0.1f) {
                    continue; // a block has gone
                }
                const float a = (static_cast<float>(b) + 0.5f) / static_cast<float>(blocks) * 6.2831853f;
                const float chord = 2.0f * curbRadius * std::sin(3.14159265f / static_cast<float>(blocks));
                const float height = procgen::range(seed + b, 72, 0.22f, 0.32f);
                nu::DrawItem curb;
                curb.mesh = &cubeMesh_;
                curb.transform = glm::translate(nu::Mat4{1.0f}, nu::Vec3{obj.position.x + std::cos(a) * curbRadius,
                                                                         height * 0.5f - 0.02f,
                                                                         obj.position.z + std::sin(a) * curbRadius}) *
                                 glm::rotate(nu::Mat4{1.0f}, -a + procgen::range(seed + b, 73, -0.06f, 0.06f),
                                             nu::Vec3{0.0f, 1.0f, 0.0f}) *
                                 glm::rotate(nu::Mat4{1.0f}, procgen::range(seed + b, 74, -0.05f, 0.05f),
                                             nu::Vec3{0.0f, 0.0f, 1.0f}) *
                                 glm::scale(nu::Mat4{1.0f}, nu::Vec3{0.42f, height, chord * 1.02f});
                const float tone = procgen::range(seed + b, 75, 0.16f, 0.23f);
                curb.material.baseColor = {tone, tone * 0.98f, tone * 0.96f, 1.0f};
                curb.material.roughness = 0.75f;
                if (selected) {
                    curb.material.emissive = {0.55f, 0.42f, 0.15f, 1.0f};
                }
                scene.draws.push_back(curb);
            }
            const float glow = 0.8f + 0.2f * std::sin(static_cast<float>(ImGui::GetTime()) * 1.3f +
                                                       static_cast<float>(i));
            // Ink: still, near-black, with a cold oily sheen; no light of its own.
            pool.material.baseColor = {0.006f, 0.007f, 0.009f, 1.0f};
            pool.material.roughness = 0.06f;
            pool.material.metallic = 0.6f;
            pool.material.mapFlags = nu::kMapWater;
            pool.material.emissive = selected ? nu::Vec4{0.6f, 0.4f, 0.2f, 1.0f}
                                              : nu::Vec4{0.004f * glow, 0.006f * glow, 0.009f * glow, 1.0f};
            pool.castShadow = false;
            scene.draws.push_back(pool);
        } else if (isPropKind(obj.kind)) {
            appendPropDraws(obj, scenery, time, selected, scene.draws, scene.pointLights);
        } else if (obj.kind == MapObjectKind::Imp && editorView) {
            nu::DrawItem enemy;
            enemy.mesh = &impMesh_;
            enemy.transform = glm::translate(nu::Mat4{1.0f}, obj.position + nu::Vec3{0.0f, 0.9f, 0.0f});
            enemy.material.baseColor = selected ? nu::Vec4{0.9f, 0.35f, 0.2f, 1.0f} : nu::Vec4{0.55f, 0.18f, 0.22f, 1.0f};
            enemy.material.emissive = selected ? nu::Vec4{0.5f, 0.15f, 0.05f, 1.0f} : nu::Vec4{0.0f};
            scene.draws.push_back(enemy);
        }
    }

    // Compulsory markers (the spawn capsule is an editor aid; hidden in play)
    if (editorView) {
        nu::DrawItem spawn;
        spawn.mesh = &playerMesh_;
        spawn.transform = glm::translate(nu::Mat4{1.0f}, arenaMap_.spawnPoint) *
                          glm::scale(nu::Mat4{1.0f}, nu::Vec3{0.85f, 0.85f, 0.85f});
        const bool sel = editorView && editorSelection_ == -2;
        spawn.material.baseColor = {0.25f, 0.75f, 0.35f, 1.0f};
        spawn.material.emissive = sel ? nu::Vec4{0.2f, 0.8f, 0.3f, 1.0f} : nu::Vec4{0.05f, 0.25f, 0.08f, 1.0f};
        scene.draws.push_back(spawn);
    }
    // Exit: always shown in the editor; in play only once the gate has opened.
    if (editorView || exitOpen()) {
        nu::DrawItem next;
        next.mesh = &cubeMesh_;
        next.transform = glm::translate(nu::Mat4{1.0f}, arenaMap_.nextLevelPoint) *
                         glm::scale(nu::Mat4{1.0f}, nu::Vec3{2.2f, 0.15f, 2.2f});
        const bool sel = editorView && editorSelection_ == -1;
        const float pulse = 0.75f + 0.25f * std::sin(time * 3.0f);
        next.material.baseColor = {0.3f, 0.2f, 0.6f, 1.0f};
        next.material.emissive = sel ? nu::Vec4{0.6f, 1.1f, 2.4f, 1.0f}
                                     : nu::Vec4{0.9f * pulse, 0.45f * pulse, 2.2f * pulse, 1.0f};
        next.castShadow = false;
        scene.draws.push_back(next);
        if (!editorView) {
            scene.pointLights.push_back({arenaMap_.nextLevelPoint + nu::Vec3{0.0f, 1.0f, 0.0f}, 6.0f,
                                         {0.55f, 0.3f, 1.0f}, 3.0f * pulse});
        }
    }
}

void GameApp::drawAggroRadii(nu::RenderScene& scene) {
    for (size_t i = 0; i < arenaMap_.objects.size(); ++i) {
        const MapObject& obj = arenaMap_.objects[i];
        if (obj.kind != MapObjectKind::Imp) {
            continue;
        }
        const bool selected = editorSelection_ == static_cast<int>(i);
        constexpr int kSeg = 24;
        for (int s = 0; s < kSeg; ++s) {
            const float a0 = (static_cast<float>(s) / static_cast<float>(kSeg)) * 6.2831853f;
            const float a1 = (static_cast<float>(s + 1) / static_cast<float>(kSeg)) * 6.2831853f;
            const nu::Vec3 p0{obj.position.x + std::cos(a0) * obj.aggroRadius, 0.16f,
                              obj.position.z + std::sin(a0) * obj.aggroRadius};
            const nu::Vec3 mid = (p0 + nu::Vec3{obj.position.x + std::cos(a1) * obj.aggroRadius, 0.16f,
                                                obj.position.z + std::sin(a1) * obj.aggroRadius}) *
                                 0.5f;
            nu::DrawItem seg;
            seg.mesh = &projectileMesh_;
            seg.transform = glm::translate(nu::Mat4{1.0f}, mid) *
                            glm::scale(nu::Mat4{1.0f}, nu::Vec3{0.35f, 0.05f, 0.35f});
            seg.material.baseColor = {0.9f, 0.25f, 0.2f, 1.0f};
            seg.material.emissive = selected ? nu::Vec4{1.0f, 0.3f, 0.15f, 1.0f} : nu::Vec4{0.4f, 0.08f, 0.05f, 1.0f};
            scene.draws.push_back(seg);
        }
    }
}

void GameApp::applySceneMood(nu::RenderScene& scene) const {
    // Arena I, after the reference: a stagnant blue-grey dawn. The low sun never clears the wall
    // (it backlights it from the vale side), mist swallows every edge of the world; warmth comes
    // only from fire, embers and Scoriath himself.
    scene.time = static_cast<float>(ImGui::GetTime());
    constexpr nu::Vec3 kMist{0.085f, 0.1f, 0.118f};
    scene.clearColor = {kMist, 1.0f};
    scene.lightDir = {-0.38f, -0.42f, 0.82f};
    scene.lightColor = {0.78f, 0.74f, 0.66f};
    scene.lightWrap = 0.25f;
    scene.ambientColor = {0.12f, 0.14f, 0.17f};
    scene.ambientGroundColor = {0.05f, 0.05f, 0.055f};
    scene.fogColor = kMist;
    scene.fogDensity = 0.011f;
    scene.fogHeightDensity = 0.035f;
    scene.fogHeightFalloff = 0.5f;
    scene.fogBaseHeight = 0.0f;
    scene.fogMax = 1.0f;

    scene.shadow.center = {0.0f, 0.0f, -2.0f};
    scene.shadow.radius = 34.0f;
    scene.shadow.strength = 0.85f;

    scene.post.exposure = 1.05f;
    scene.post.bloomIntensity = 0.7f;
    scene.post.bloomThreshold = 1.0f;
    scene.post.vignette = 0.3f;
    scene.post.grain = 0.03f;
    scene.post.saturation = 0.82f;
    scene.post.contrast = 1.06f;
    scene.post.lift = {0.004f, 0.006f, 0.009f}; // cold shadows
    scene.post.gain = {1.0f, 1.0f, 1.02f};

    // Static lights: vale windows, gate runes, the ink shore and the ink fall.
    scene.pointLights.insert(scene.pointLights.end(), arena_.lights.begin(), arena_.lights.end());
}

void GameApp::onRender(float) {
    nu::RenderScene scene;
    applySceneMood(scene);
    scene.draws = arena_.draws;
    {
        // The gate sinks into the ground once the arena is cleared; its runes flare as it goes.
        const float t = encounter_.gateOpen;
        const float eased = t * t * (3.0f - 2.0f * t);
        const nu::Mat4 sink = glm::translate(nu::Mat4{1.0f}, nu::Vec3{0.0f, -(arena_.gateHalfExtents.y * 2.0f + 0.2f) * eased, 0.0f});
        nu::DrawItem gate = arena_.gate;
        gate.transform = sink * gate.transform;
        scene.draws.push_back(gate);
        nu::DrawItem runes = arena_.gateRunes;
        runes.transform = sink * runes.transform;
        const float flare = 1.0f + 2.5f * std::sin(3.14159265f * t);
        runes.material.emissive = runes.material.emissive * flare;
        scene.draws.push_back(runes);
    }

    const bool editorView = screen_ == AppScreen::MapEditor;
    drawMapObjects(scene, editorView || screen_ == AppScreen::MainMenu);
    if (editorView) {
        drawAggroRadii(scene);
    }

    if (!editorView) {
        drawScorchZones(scene);
        drawEncounterFx(scene);
        for (const ImpEnemy& imp : imps_) {
            if (!imp.alive) {
                continue;
            }
            nu::DrawItem impDraw;
            impDraw.mesh = &impMesh_;
            const float rising = imp.riseTimer > 0.0f ? std::pow(imp.riseTimer / 0.7f, 1.5f) : 0.0f;
            impDraw.transform =
                glm::translate(nu::Mat4{1.0f}, imp.position + nu::Vec3{0.0f, 0.9f - 1.9f * rising, 0.0f});
            if (imp.windupFlashTimer > 0.0f) {
                const float flash = imp.windupFlashTimer / kImpWindupFlashDuration;
                impDraw.material.baseColor = {0.95f, 0.88f, 0.20f + 0.15f * flash, 1.0f};
                impDraw.material.emissive = {4.0f * flash, 3.4f * flash, 0.4f * flash, 1.0f};
            } else if (imp.hitFlashTimer > 0.0f) {
                const float flash = imp.hitFlashTimer / kHitFlashDuration;
                impDraw.material.baseColor = {0.95f, 0.55f + 0.35f * flash, 0.45f, 1.0f};
                impDraw.material.emissive = {3.0f * flash, 1.0f * flash, 0.4f * flash, 1.0f};
            } else if (!imp.burnStacks.empty()) {
                impDraw.material.baseColor = {0.7f, 0.22f, 0.12f, 1.0f};
                impDraw.material.emissive = {0.55f, 0.18f, 0.04f, 1.0f};
            } else if (imp.aggroed) {
                impDraw.material.baseColor = {0.42f, 0.08f, 0.12f, 1.0f};
                impDraw.material.emissive = {0.3f, 0.03f, 0.05f, 1.0f};
            } else {
                impDraw.material.baseColor = {0.34f, 0.09f, 0.14f, 1.0f};
            }
            impDraw.material.roughness = 0.65f;
            impDraw.material.rim = {0.55f, 0.62f, 0.7f, 0.45f}; // cold ink-wet silhouette
            scene.draws.push_back(impDraw);
        }

        for (const Projectile& proj : projectiles_) {
            nu::DrawItem shot;
            shot.mesh = &projectileMesh_;
            const float scale = proj.owner == ProjectileOwner::Player ? 0.22f : 0.26f;
            shot.transform =
                glm::translate(nu::Mat4{1.0f}, proj.position) * glm::scale(nu::Mat4{1.0f}, nu::Vec3{scale});
            if (proj.owner == ProjectileOwner::Player) {
                shot.material.baseColor = {1.0f, 0.55f, 0.15f, 1.0f};
                shot.material.emissive = {6.0f, 2.2f, 0.4f, 1.0f};
                scene.pointLights.push_back({proj.position, 7.0f, {1.0f, 0.5f, 0.15f}, 5.0f});
            } else {
                shot.material.baseColor = {0.35f, 0.85f, 0.28f, 1.0f};
                shot.material.emissive = {0.8f, 3.5f, 0.6f, 1.0f};
                scene.pointLights.push_back({proj.position, 5.0f, {0.35f, 1.0f, 0.3f}, 3.0f});
            }
            shot.castShadow = false;
            scene.draws.push_back(shot);
        }

        for (const TrailParticle& p : trailParticles_) {
            const float t = std::clamp(p.age / p.lifetime, 0.0f, 1.0f);
            const float sc = p.scale * (1.0f - t * 0.7f);
            nu::DrawItem spark;
            spark.mesh = &projectileMesh_;
            spark.transform = glm::translate(nu::Mat4{1.0f}, p.position) * glm::scale(nu::Mat4{1.0f}, nu::Vec3{sc});
            spark.material.baseColor = {1.0f, 0.45f + 0.3f * (1.0f - t), 0.08f, 1.0f - t};
            spark.material.emissive = {(1.0f - t) * 3.5f, (1.0f - t) * 1.0f, 0.1f, 1.0f};
            spark.blend = nu::BlendMode::Additive;
            spark.castShadow = false;
            scene.draws.push_back(spark);
        }

        for (const MeleeSlashVfx& slash : meleeVfx_) {
            const float t = slash.age / slash.lifetime;
            const nu::Vec3 right = glm::normalize(glm::cross(slash.forward, nu::Vec3{0.0f, 1.0f, 0.0f}));
            nu::Mat4 basis{1.0f};
            basis[0] = nu::Vec4{right * (1.9f * (1.0f - t * 0.35f)), 0.0f};
            basis[1] = nu::Vec4{0.0f, 0.28f, 0.0f, 0.0f};
            basis[2] = nu::Vec4{slash.forward * 0.22f, 0.0f};
            nu::DrawItem arc;
            arc.mesh = &projectileMesh_;
            arc.transform = glm::translate(nu::Mat4{1.0f}, slash.position) * basis;
            arc.material.baseColor = {0.95f, 0.85f, 0.55f, 1.0f - t};
            arc.material.emissive = {(1.0f - t) * 3.0f, (1.0f - t) * 2.2f, (1.0f - t) * 0.8f, 1.0f};
            arc.blend = nu::BlendMode::Additive;
            arc.castShadow = false;
            scene.draws.push_back(arc);
        }
    }

    motes_.appendDraws(projectileMesh_, scene.draws);

    if (screen_ == AppScreen::Playing || screen_ == AppScreen::Paused || screen_ == AppScreen::Death ||
        screen_ == AppScreen::Intro || (screen_ == AppScreen::Settings && settingsReturn_ == AppScreen::Paused)) {
        drawPlayer(scene);
        if (ultActive()) {
            scene.pointLights.push_back({character().position() + nu::Vec3{0.0f, 1.0f, 0.0f}, 8.0f,
                                         {1.0f, 0.45f, 0.12f}, 6.0f});
        }
        drawBarrierAura(scene);
    }

    renderer().beginFrame();
    renderer().drawScene(camera(), scene);

    imgui().beginFrame();
    updateScreenTransition();
    switch (screen_) {
    case AppScreen::MainMenu:
        drawMainMenu();
        break;
    case AppScreen::Intro:
        drawIntroOverlay();
        break;
    case AppScreen::Playing:
        drawGameplayHud();
        break;
    case AppScreen::Paused:
        drawGameplayHud();
        drawPauseMenu();
        break;
    case AppScreen::Death:
        drawGameplayHud();
        drawDeathMenu();
        break;
    case AppScreen::Settings:
        if (settingsReturn_ == AppScreen::Paused) {
            drawGameplayHud();
        }
        drawSettingsMenu();
        break;
    case AppScreen::MapEditor:
        drawMapEditorUi();
        break;
    }
    updateUiSounds();
    ui::drawScreenFade(screenFade_);

    renderer().endFrame([this](VkCommandBuffer cmd) { imgui().endFrame(cmd); });
}

} // namespace nine
