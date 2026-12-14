#pragma once

#include "ambient_fx.hpp"
#include "arena_greybox.hpp"
#include "map_data.hpp"
#include "player_animator.hpp"
#include "player_body.hpp"
#include "props.hpp"
#include "settings.hpp"
#include "sound_bank.hpp"
#include "ui/hud.hpp"
#include "nu/application.hpp"
#include "nu/assets/asset_hot_reload.hpp"
#include "nu/assets/model_asset.hpp"
#include "nu/physics/physics_world.hpp"
#include "nu/render/mesh.hpp"
#include "nu/render/vulkan_device.hpp"

#include <array>
#include <optional>
#include <random>
#include <vector>

namespace nine {

enum class AppScreen {
    MainMenu,
    Intro, ///< Waking on the shore of Inkin (new runs only; retries skip it).
    Playing,
    Paused,
    Death,
    Settings,
    MapEditor
};

enum class ProjectileOwner {
    Player,
    Imp
};

enum class ImpAiState {
    Roam,
    Aggro
};

struct ImpEnemy {
    nu::Vec3 position{18.0f, 0.0f, 14.0f};
    nu::Vec3 spawnPosition{18.0f, 0.0f, 14.0f};
    nu::Vec3 roamTarget{18.0f, 0.0f, 14.0f};
    float hp = 360.0f;
    float maxHp = 360.0f;
    float aggroRadius = 16.0f;
    bool alive = true;
    bool aggroed = false;
    float hitFlashTimer = 0.0f;
    float windupFlashTimer = 0.0f;
    float windupTimer = 0.0f;
    bool windingUp = false;
    float attackCooldown = 0.0f;
    float roamRetargetTimer = 0.0f;
    float scorchDpsAccum = 0.0f;
    float burnDpsAccum = 0.0f;
    ImpAiState ai = ImpAiState::Roam;
    float riseTimer = 0.0f; ///< > 0 while climbing out of an ink pool (inactive, untouchable)
    std::vector<float> burnStacks{};
};

enum class EncounterPhase {
    Fighting,    ///< Imps of the current wave are alive (or about to be checked)
    InkStirring, ///< Between waves: the next wave is telegraphed in the ink pools
    Cleared      ///< All waves dead; the gate sinks and the path opens
};

/// One Imp about to climb out of an ink pool.
struct InkRise {
    nu::Vec3 position{};
    float delay = 0.0f; ///< Until the Imp emerges
    float total = 0.0f; ///< Full telegraph length (drives the VFX)
};

struct EncounterState {
    EncounterPhase phase = EncounterPhase::Fighting;
    int wave = 0; ///< 0-based; wave 0 is the Imps placed in the map
    float phaseTimer = 0.0f;
    std::vector<InkRise> rising;
    float gateOpen = 0.0f; ///< 0 closed .. 1 fully sunk
    float bannerTimer = 0.0f;
    float bannerDuration = 1.0f;
    const char* banner = nullptr;
    char bannerSub[64]{};
};

struct Projectile {
    nu::Vec3 position{};
    nu::Vec3 velocity{};
    float lifetime = 0.0f;
    float radius = 0.18f;
    float damage = 60.0f;
    float gravity = 0.0f;
    ProjectileOwner owner = ProjectileOwner::Player;
    float trailEmitTimer = 0.0f;
    bool appliesBurn = false;
};

struct ScorchZone {
    nu::Vec3 position{};
    float radius = 1.1f;
    float remaining = 3.0f;
};

struct TrailParticle {
    nu::Vec3 position{};
    float age = 0.0f;
    float lifetime = 0.35f;
    float scale = 0.14f;
};

struct MeleeSlashVfx {
    nu::Vec3 position{};
    nu::Vec3 forward{};
    float age = 0.0f;
    float lifetime = 0.22f;
};

struct DamageNumber {
    nu::Vec3 worldPos{};
    float amount = 0.0f;
    float age = 0.0f;
    float lifetime = 0.85f;
};

struct PlayerCombat {
    float hp = 500.0f;
    float maxHp = 500.0f;
    int shotsInClip = 0;
    int clipSize = 6;
    float fireCooldown = 0.0f;
    float fireInterval = 0.35f;
    float reloadTimer = 0.0f;
    float reloadDuration = 1.75f;
    bool reloading = false;

    float meleeCooldown = 0.0f;
    float meleeCooldownDuration = 3.0f;
    float dashCooldown = 0.0f;
    float dashCooldownDuration = 6.0f;
    float barrierCooldown = 0.0f;
    float barrierCooldownDuration = 16.0f;
    float barrierTimer = 0.0f;
    float barrierHp = 0.0f;
    float ultCooldown = 0.0f;
    float ultCooldownDuration = 45.0f;
    float ultTimer = 0.0f;
    float dashSpeedTimer = 0.0f;

    float damageFlash = 0.0f;
};

struct SkillTreeState {
    bool minorDashSteer = false;
    bool minorBarrierReload = false;
    bool majorDashSpeed = false;
    bool majorBarrierNova = false;
};

struct UiIcon {
    nu::AllocatedImage image{};
    VkDescriptorSet descriptor = VK_NULL_HANDLE;
};

class GameApp final : public nu::Application {
public:
    GameApp();

protected:
    void configureCharacter(nu::CharacterDesc& desc) override;
    void onInit() override;
    void onShutdown() override;
    void onFixedUpdate(float dt) override;
    void onVariableUpdate(float dt) override;
    void onRender(float alpha) override;
    void onEscapePressed() override;

private:
    void buildArenaOne();
    void rebuildMapCollisions();
    void tryLoadUrns();
    void loadEnvModels();
    [[nodiscard]] SceneryMeshes sceneryMeshes() const;
    void setupHotReload();
    void loadAbilityIcons();
    void destroyAbilityIcons();
    void applySettings();
    void applyVolumes();
    // Audio (sound events, loops, listener, footsteps)
    [[nodiscard]] std::filesystem::path audioRoot() const;
    void rescanSounds();
    void restartWorldLoops();
    void updateAudio(float dt);
    void updateFootsteps();
    // Player model (player_animator.hpp)
    [[nodiscard]] PlayerAnimInput playerAnimInput();
    void updatePlayerAnimation(float dt);
    void drawPlayer(nu::RenderScene& scene);
    void openSettings(AppScreen returnScreen);
    void closeSettings();
    void enterMainMenu();
    void enterMapEditor();
    void leaveMapEditor(bool save);
    void startPlay();
    void startIntro();
    void updateIntro(float dt);
    /// World point under the crosshair (enemy, prop, ground or far point) that shots aim at.
    [[nodiscard]] nu::Vec3 crosshairAimPoint();
    void playUiBack();
    /// Menu hover / confirm sounds from ImGui's hovered widget; call once per frame after the UI.
    void updateUiSounds();
    void pollIntroSkip(); ///< fixed step: Space / E / Enter skip the intro (latched presses)
    void finishIntro();
    void drawIntroOverlay();
    /// Ember-crack brightness for Scoriath (multiplies his emissive map): breathing, flares, low-HP dim.
    [[nodiscard]] float emberScale() const;
    void pauseGame();
    void resumeGame();
    void killPlayer();
    void resetEncounter();
    void syncImpsFromMap();
    // Encounter (game_encounter.cpp)
    void resetEncounterState();
    void updateEncounter(float dt);
    void scheduleInkRises();
    void spawnRisenImp(const nu::Vec3& position);
    void setGateClosed(bool closed);
    void showBanner(const char* title, const char* sub, float seconds);
    void keepImpOnGround(ImpEnemy& imp);
    void devClearArena();
    void drawEncounterFx(nu::RenderScene& scene);
    [[nodiscard]] int waveCount() const;
    [[nodiscard]] bool exitOpen() const;
    [[nodiscard]] nu::Vec3 dashDestination(const nu::Vec3& start, const nu::Vec3& dir) const;
    void killImp(ImpEnemy& imp);
    /// Capsule centre for a fresh start / retry: on the ground under the map's spawn marker.
    [[nodiscard]] nu::Vec3 spawnPosition() const;
    void pickImpRoamTarget(ImpEnemy& imp);
    void tryFireProjectile();
    void tryMeleeAttack();
    void tryDash();
    void tryBarrier();
    void tryUltimate();
    void tryReload();
    void onBarrierExpired();
    void triggerBarrierNova();
    void beginImpWindup(ImpEnemy& imp);
    void triggerHitFeel(bool heavy);
    void updateHitFeel(float dt);
    void updatePlayerMoveSpeed();
    void toggleSkillTree();
    void closeSkillTree();
    void tryUnlockSkill(int nodeId);
    void updateCombat(float dt);
    void updateImpAi(float dt);
    void updateImpAiOne(ImpEnemy& imp, float dt);
    void updateProjectiles(float dt);
    void updateZonesAndBurns(float dt);
    void updateVfx(float dt);
    void updateDamageNumbers(float dt);
    void updateNextLevelTrigger();
    void updateMapEditor(float dt);
    void damageImp(ImpEnemy& imp, float amount, const nu::Vec3& hitPos, bool applyBurn = false);
    void damagePlayer(float amount, const nu::Vec3& hitPos);
    void spawnImpSpit(ImpEnemy& imp);
    void spawnDamageNumber(const nu::Vec3& worldPos, float amount);
    void drawMainMenu();
    void drawPauseMenu();
    void drawDeathMenu();
    void drawSettingsMenu();
    void drawMapEditorUi();
    void drawGameplayHud();
    [[nodiscard]] ui::HudModel buildHudModel();
    void drawSkillTreePanel();
    void updateMenuCamera(float dt);
    void updateScreenTransition();
    void drawBarrierAura(nu::RenderScene& scene);
    void drawScorchZones(nu::RenderScene& scene);
    void drawMapObjects(nu::RenderScene& scene, bool editorView);
    void drawAggroRadii(nu::RenderScene& scene);
    void applySceneMood(nu::RenderScene& scene) const;

    [[nodiscard]] bool isSimulating() const;
    [[nodiscard]] bool barrierActive() const;
    [[nodiscard]] bool ultActive() const;
    [[nodiscard]] bool playerInInkPool();
    [[nodiscard]] float currentFireInterval() const;
    [[nodiscard]] float currentReloadDuration() const;
    [[nodiscard]] float currentFireDamage() const;
    [[nodiscard]] float gui() const;
    [[nodiscard]] float impMoveMultiplier(const ImpEnemy& imp) const;
    [[nodiscard]] nu::Vec3 playerFlatForward();
    [[nodiscard]] nu::Vec3 playerFlatMoveDir();
    [[nodiscard]] std::filesystem::path arenaMapPath() const;
    [[nodiscard]] bool screenToGround(float screenX, float screenY, nu::Vec3& out);

    AppScreen screen_ = AppScreen::MainMenu;
    AppScreen settingsReturn_ = AppScreen::MainMenu;
    SettingsTab settingsTab_ = SettingsTab::General;
    GameSettings settings_{};
    bool skillTreeOpen_ = false;
    SkillTreeState skills_{};
    ArenaMap arenaMap_{};
    int editorSelection_ = -3; // -2 spawn, -1 nextLevel, >=0 object, -3 none
    bool editorDragging_ = false;
    MapObjectKind editorPlaceKind_ = MapObjectKind::Imp;

    ArenaMeshes arenaMeshes_{};
    nu::GpuMesh flutedMesh_{};
    nu::GpuMesh cubeMesh_{};
    nu::GpuMesh cylinderMesh_{};
    nu::GpuMesh taperMesh_{};
    nu::GpuMesh bowlMesh_{};
    nu::GpuMesh playerMesh_{};
    nu::GpuMesh impMesh_{};
    nu::GpuMesh projectileMesh_{};
    ArenaGreybox arena_{};
    bool meshesReady_ = false;

    std::optional<nu::ModelAsset> urnProp_;
    PlayerAnimator playerAnim_; ///< Scoriath; falls back to the capsule if the model is missing.
    /// Optional authored / CC0 replacements for prop stand-ins (models/env/<kind>.glb).
    std::array<std::optional<nu::ModelAsset>, static_cast<size_t>(MapObjectKind::Count)> envModels_{};
    nu::AssetHotReload hotReload_;

    std::vector<nu::PhysicsBodyId> mapBodies_;
    std::vector<Obstacle> obstacles_;
    nu::PhysicsBodyId gateBody_{};
    EncounterState encounter_{};
    AmbientMotes motes_;

    SoundBank sounds_;
    nu::SoundHandle ambienceLoop_ = 0;
    nu::SoundHandle musicLoop_ = 0;
    Loop musicPlaying_ = Loop::Count;
    nu::SoundHandle ultLoop_ = 0;
    std::vector<nu::SoundHandle> worldLoops_; // braziers, ink pools
    nu::Vec3 lastStepPos_{0.0f};
    float stepDistance_ = 0.0f;
    float hurtSoundCooldown_ = 0.0f;

    std::array<UiIcon, 4> abilityIcons_{};

    std::vector<ImpEnemy> imps_{};
    PlayerCombat player_{};
    int nox_ = 0;
    int pureNox_ = 0;
    float hitstopTimer_ = 0.0f;
    float cameraKickPitch_ = 0.0f;
    std::vector<Projectile> projectiles_;
    std::vector<ScorchZone> scorchZones_;
    std::vector<TrailParticle> trailParticles_;
    std::vector<MeleeSlashVfx> meleeVfx_;
    std::vector<DamageNumber> damageNumbers_;
    std::mt19937 rng_{std::random_device{}()};

    // Presentation-only state (UI animation, transitions, menu camera).
    ui::Hud hud_;
    float hitMarker_ = 0.0f;
    float menuTime_ = 0.0f;
    float screenTime_ = 0.0f;
    float introTime_ = 0.0f;
    float abilityInputLockout_ = 0.0f; ///< > 0: ability / fire input ignored (just after the intro)
    bool requireFireRelease_ = false;
    ImGuiID uiHoveredId_ = 0;
    float uiHoverCooldown_ = 0.0f;
    bool uiBackPlayed_ = false;   ///< fire waits until LMB is released (the click that skipped)
    float screenFade_ = 0.0f;
    AppScreen lastScreen_ = AppScreen::MainMenu;
};

} // namespace nine
