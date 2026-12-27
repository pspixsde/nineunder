#pragma once

#include "ambient_fx.hpp"
#include "ability_fx.hpp"
#include "body_fire.hpp"
#include "body_contact.hpp"
#include "breakables.hpp"
#include "bridge_chain.hpp"
#include "comb.hpp"
#include "camera_feel.hpp"
#include "cutscene.hpp"
#include "den_chains.hpp"
#include "arena_greybox.hpp"
#include "vale.hpp"
#include "xp_trails.hpp"
#include "curse_play.hpp"
#include "arena_terrain.hpp"
#include "enemy.hpp"
#include "encounter.hpp"
#include "finisher.hpp"
#include "toll_break.hpp"
#include "map_data.hpp"
#include "impact_fx.hpp"
#include "ink_fx.hpp"
#include "player_footing.hpp"
#include "kit_math.hpp"
#include "knockdown.hpp"
#include "snare.hpp"
#include "navigation.hpp"
#include "player_animator.hpp"
#include "enemy_animator.hpp"
#include "player_body.hpp"
#include "progression.hpp"
#include "props.hpp"
#include "run_state.hpp"
#include "settings.hpp"
#include "skill_tree.hpp"
#include "sludge_fx.hpp"
#include "hive_fx.hpp"
#include "bile_fx.hpp"
#include "sound_bank.hpp"
#include "surface.hpp"
#include "terrain.hpp"
#include "tuning.hpp"
#include "ui/hud.hpp"
#include "nu/application.hpp"
#include "nu/assets/asset_hot_reload.hpp"
#include "nu/assets/model_asset.hpp"
#include "nu/physics/physics_world.hpp"
#include "nu/render/mesh.hpp"
#include "nu/render/vulkan_device.hpp"

#include <array>
#include <filesystem>
#include <fstream>
#include <optional>
#include <random>
#include <map>
#include <vector>

namespace nine {

enum class AppScreen {
    MainMenu,
    Intro, ///< Waking on the shore of Inkin (new runs only; retries skip it).
    Playing,
    Cutscene, ///< The gate opening, or the way through it: the world runs, he is not steered.
    Paused,
    Death,
    Settings,
    MapEditor
};

enum class ProjectileOwner {
    Player,
    Enemy
};

enum class EncounterPhase {
    Fighting,    ///< Check for reinforcements or a completed wave.
    Stirring,    ///< Between waves: the next one is on its way out of husks, crevices and the den.
    Den,         ///< Wait for the player to finish an action.
    Wardens,     ///< Both twins must die before the gate can move.
    Cleared      ///< The gate sinks and the path opens
};

/// One enemy of a wave that is about to come out.
struct Arrival {
    EnemyType type = EnemyType::Imp;
    int from = -1;       ///< The husk or the crevice it is in (index into the map's objects); -1: the den.
    float delay = 0.0f;  ///< Until it comes.
    float total = 0.0f;  ///< The whole warning.
    float rattle = 0.0f; ///< Until its husk shakes again.
};

/// How far he has got in one of the map's places (MapPlace).
struct PlaceState {
    std::string title;    ///< Its name in capitals.
    bool entered = false;
    int wave = 0;         ///< The next of its waves.
};

/// One of the chains that hold up the drawbridge: from its anchor round the drum of the nearest pylon to the leaf.
struct TollChain {
    size_t anchor = 0;    ///< Index into the map's objects.
    int place = -1;       ///< Where the anchor stands.
    size_t pylon = 0;     ///< Another: the one it runs over.
    float side = 1.0f;    ///< Of the bridge, in its own space.
    nu::Vec3 shackle{};
    BridgeChain body;
    float quiet = 0.0f;   ///< Until its links are heard again.
    float broken = -1.0f; ///< Seconds since.
};

/// Arena II: how far the way to Velmora is (game_comb.cpp).
struct CombWay {
    int nests = 0;     ///< So many hang at the ends of the branches...
    int down = 0;      ///< ...and so many of them he has destroyed.
    bool open = false;
};

struct EncounterState {
    EncounterPhase phase = EncounterPhase::Fighting;
    float phaseTimer = 0.0f;
    WaveQueue wave;
    std::vector<Arrival> arriving;
    std::vector<size_t> hatched; ///< Husks gone to pieces since the last tick with an Imp in them.
    float twitch = 0.0f;         ///< Until one of the full husks near him stirs.
    bool gateMoving = false; ///< Cleared, and the gate has been set going (by its scene).
    float gateOpen = 0.0f; ///< 0 closed .. 1 fully sunk
    float valeLeft = 1.0f; ///< Sun-Glint Vale behind the wall: it dissolves as he walks into it (1 .. 0).
    std::vector<PlaceState> places; ///< One per place of the map.
    int place = -1;                 ///< Whose wave `wave` is.
    std::vector<TollChain> tolls;
    float bridgeTime = -1.0f;       ///< Into its scene; < 0: still up.
    CombWay comb;
    float bannerTimer = 0.0f;
    float bannerDuration = 1.0f;
    const char* banner = nullptr;
    char bannerSub[64]{};
};

/// While AppScreen::Death.
struct Death {
    float time = 0.0f;        ///< Into the fall (fixed steps).
    float shown = 0.0f;       ///< Into the death screen: runs ahead once skipped.
    bool skipped = false;
    nu::Vec3 slide{0.0f};     ///< His speed when he was struck down.
    float viewTurn = 0.0f;    ///< Degrees the camera goes round him; 0: no room.
    std::string place;        ///< Where he fell, in capitals.
};

/// The scene on screen while AppScreen::Cutscene (cutscene.hpp has its shots).
struct Cutscene {
    CutsceneKind kind = CutsceneKind::Gate;
    float time = 0.0f;
    float skipped = -1.0f; ///< Seconds since a key skipped it; it fades to black and is over.
    bool swing = false;    ///< Vale: the first shot moves out of his own view instead of cutting.
    float cameAt = 0.0f;   ///< Vale: his pace as he stepped through, m/s.
    nu::Vec3 frontFeet{0.0f}; ///< Vale: where he was when the picture went round in front of him.
};

struct Projectile {
    nu::Vec3 position{};
    nu::Vec3 velocity{};
    nu::Vec3 muzzle{};      ///< Drawn this far off (it leaves a claw), closing on the true path ...
    nu::Vec3 muzzleStart{}; ///< ... from this ...
    float converge = 1.0f;  ///< ... over this many metres,
    float travelled = 0.0f; ///< of which it has flown these.
    float lifetime = 0.0f;
    float radius = 0.18f;
    float damage = 60.0f;
    float gravity = 0.0f;
    ProjectileOwner owner = ProjectileOwner::Player;
    int wake = 0;           ///< AbilityFx: the fire it drags behind it.
    bool appliesBurn = false;
    bool heavy = false;     ///< Pyroclasm: the last shot of a clip; bursts on impact.
    bool heavyFeel = false; ///< Heavy hitstop / camera kick on a hit (ult shots, heavy shots).
    int source = -1;        ///< Enemy shots: enemies_ index of the shooter (Returning Fire).
    float seed = 0.0f;      ///< Enemy shots: no two ropes of sludge alike.
    float swallowed = -1.0f; ///< >= 0: seconds since the dark of a den took it; it flies on, dwindling, and hits nothing more.
    bool onBarrier = false; ///< Enemy shots: it broke on the barrier's skin; no longer drawn inside it.
    int drawnBy = -1;       ///< His shots: enemies_ index of the Warden whose lantern has hold of it...
    float drawn = 0.0f;     ///< ...for so many seconds.
    // Out of a Warden's lantern (game_wardens.cpp): first to its place round him, then at him.
    bool flame = false;
    bool homing = false;
    bool spent = false;     ///< It has missed him and flies straight on.
    float bearing = 0.0f;   ///< Where its place round him lies.
    float age = 0.0f;       ///< Seconds since it left the lantern, or since it turned on him.
};

/// A Warden's chain snare in the air (game_snare.cpp).
struct Snare {
    nu::Vec3 position{0.0f}; ///< Its ring.
    nu::Vec3 velocity{0.0f};
    nu::Vec3 offset{0.0f};   ///< Drawn this far off at first: it comes out of a whirl, not out of his hand.
    float age = 0.0f;
    float yaw = 0.0f;        ///< Of whoever threw it.
    float spin = 1.0f;       ///< Which way round: his twin whirls it the other way.
    bool missed = false;
    bool gone = false;
};

/// A loose link of it, or a ball, on its way to the ground.
struct ChainBit {
    Shard body{};
    nu::Vec3 wasAt{0.0f}; ///< One tick ago.
    nu::Quat wasTurned{1.0f, 0.0f, 0.0f, 0.0f};
    bool ball = false;
    float heat = 0.0f; ///< 0..1 when it broke.
};

struct ScorchZone {
    nu::Vec3 position{};
    float radius = 1.1f;
    float remaining = 3.0f;
    float duration = 3.0f; ///< Starting `remaining` (for the fade).
    bool molten = false;   ///< Laid by the lava wave (Molten Wake), not the dash.
};

struct TrailParticle {
    nu::Vec3 position{};
    float age = 0.0f;
    float lifetime = 0.35f;
    float scale = 0.14f;
    nu::Vec3 axis{0.0f, 1.0f, 0.0f}; ///< Which way the flame lies.
    float stretch = 1.9f;            ///< Its length over its width.
    bool clearAim = true;            ///< Fades out where it would cover the crosshair (not a blast: it lands there).
};

/// Embers or ink thrown off where a shot hits the world (PLAYTEST #5a).
struct ImpactParticle {
    nu::Vec3 position{};
    nu::Vec3 velocity{};
    float age = 0.0f;
    float lifetime = 0.5f;
    float scale = 0.08f;
    bool ink = false;
    bool lava = false;
    bool rock = false; ///< A tumbling chunk of glowing crust.
};

/// A scorch mark left on the surface a shot hit; fades out. (Splats: SludgeFx.)
struct ImpactDecal {
    nu::Vec3 position{};
    nu::Vec3 normal{0.0f, 1.0f, 0.0f};
    float radius = 0.5f;
    float spin = 0.0f; ///< Radians about the normal, so marks do not line up.
    float age = 0.0f;
    float lifetime = 7.0f;
};

/// A short point-light flash at an impact.
struct ImpactFlash {
    nu::Vec3 position{};
    nu::Vec3 color{1.0f};
    float radius = 6.0f;
    float intensity = 6.0f;
    float age = 0.0f;
    float lifetime = 0.15f;
};

/// Q: a wave of molten rock rolling forward over the ground (PLAYTEST #16a). Two flows start at
/// his hands and meet in front of him; the crest hits each enemy once as it passes.
struct LavaWave {
    nu::Vec3 origin{};              ///< On the ground in front of him.
    nu::Vec3 dir{0.0f, 0.0f, 1.0f}; ///< Flat.
    std::array<nu::Vec3, 2> vents{}; ///< Palm positions projected to the terrain at release.
    float front = 0.0f;             ///< Metres the crest has rolled.
    float reach = 0.0f;             ///< Where it stops (range, or a wall / the shore).
    float age = 0.0f;
    float settled = 0.0f;           ///< Seconds since the crest stopped (it sinks, the path cools).
    float nextMark = 0.0f;          ///< Distance of the next scorch mark left behind.
    bool burns = false;             ///< Cast during the ultimate: hits apply burn.
    bool felt = false;              ///< Hit feel and hit sound already played.
    std::vector<size_t> hit;        ///< enemies_ indices already struck.
    std::vector<size_t> props;      ///< Map objects already struck.
};

/// A piece of a broken prop on its way to the ground.
struct PropShard {
    Shard body{};
    nu::PhysicsBodyId rigid{};  ///< Moved by the physics engine until it lies still (cages); then it stays for good.
    nu::Vec3 wasAt{0.0f};       ///< One tick ago, for drawing in between.
    nu::Quat wasTurned{1.0f, 0.0f, 0.0f, 0.0f};
    const EnvArt::Shard* piece = nullptr;
    float scale = 1.0f;
};

/// XP that still has to come out of what it was earned for (game_xp.cpp).
struct XpSource {
    int enemy = -1;         ///< The body it comes out of, once that lies still; -1: broken pieces...
    nu::Vec3 at{0.0f};      ///< ...round here...
    float reach = 1.0f;     ///< ...this far off.
    XpLook look{};
    int left = 0;
    float wait = 0.0f;
    float every = 0.05f;    ///< Seconds between two bits.
    int prize = 0;
};

/// A looping sound and the map object it belongs to.
struct WorldLoop {
    nu::SoundHandle handle = 0;
    size_t object = 0;
};

struct DamageNumber {
    nu::Vec3 worldPos{};
    float amount = 0.0f;
    float age = 0.0f;
    float lifetime = 0.85f;
    bool heal = false; ///< HP he got back.
};

/// A spark of what burnt in a finished Imp, on its way into him.
struct DrainEmber {
    nu::Vec3 position{};
    nu::Vec3 velocity{};
    float age = 0.0f;
    float lifetime = 0.6f;
    float size = 0.05f;
};

/// Moment-to-moment player combat state. Durations, sizes and damage come from `Tuning`.
struct PlayerCombat {
    int shotsInClip = 0;
    float fireCooldown = 0.0f;
    float reloadTimer = 0.0f;
    float reloadDuration = 0.0f; ///< Snapshot at start, even if the ultimate ends mid-reload.
    bool reloading = false;

    float meleeCooldown = 0.0f; ///< Lava wave: until the next charge.
    std::vector<WaveWindup> windups;
    float braceTimer = 0.0f;    ///< > 0 while the lava wave roots him.
    int waveCharges = 1;        ///< Lava wave charges ready (Twin Flow holds more than one).
    float dashCooldown = 0.0f;
    float barrierCooldown = 0.0f;
    float barrierTimer = 0.0f;
    float barrierHp = 0.0f;
    float ultCooldown = 0.0f;
    float ultTimer = 0.0f;
    float ultWindup = 0.0f; ///< > 0 until he erupts.
    float ultHold = 0.0f;   ///< > 0 while the cast holds him.
    float dashSpeedTimer = 0.0f;
    // The sprint-dash in progress (PLAYTEST #13).
    float dashTimer = 0.0f;          ///< > 0 while dashing.
    nu::Vec3 dashDir{0.0f, 0.0f, 1.0f}; ///< Flat; steered toward input / aim while dashing.
    nu::Vec3 dashStart{0.0f};
    nu::Vec3 dashLastPos{0.0f};      ///< Where he was last tick (to tell when a wall stops him).
    float dashOver = 0.0f;           ///< Seconds it has gone on to come out of a heavy body.
    float dashExpected = 0.0f;       ///< Metres he should have covered since last tick.
    int dashBlockedTicks = 0;
    float dashScorchDistance = 0.0f; ///< Metres since the last scorch patch.
    std::vector<size_t> dashHits;    ///< Cinder Rush: enemies_ indices this dash already struck.

    int caughtBy = -1;       ///< enemies_ index of the Warden whose boot is on its way: there is no getting out of it.
    Knockdown knock;         ///< Off his feet: until he is up again he can do nothing, and nothing hurts him.
    Bonds bonds;             ///< The Wardens' chains are on him: he can do nothing, and nothing hurts him.
    float spared = 0.0f;     ///< Seconds after it that nothing hurts him yet.

    Finisher finisher;       ///< The one in progress.
    int finisherPrompt = -1; ///< enemies_ index of the Imp a press would finish now.
    float finisherPress = 0.0f; ///< Seconds the last press still counts; it waits for the lava wave to let him go.
    TollBreak toll;          ///< The stone he is breaking by hand.
    int tollPrompt = -1;     ///< Map object of the toll stone the Interact key would break now.

    Regen regen;             ///< HP a finisher is still giving back.
    float healGlow = 0.0f;   ///< 1 while HP comes in, then fading.

    float damageFlash = 0.0f;
};

struct UiIcon {
    nu::AllocatedImage image{};
    VkDescriptorSet descriptor = VK_NULL_HANDLE;
};

/// Everything that is one level's: the two that are built change places (GameApp::swapLevel).
struct LevelWorld {
    ArenaMap map{};
    ArenaGreybox arena{};
    Terrain terrain{};
    ArenaGround ground{};
    NavGrid nav{};
    std::vector<NavObstacle> navObstacles;
    std::vector<Obstacle> obstacles;
    std::vector<nu::PhysicsBodyId> terrainBodies;
    std::vector<std::vector<nu::PhysicsBodyId>> mapBodies;
    std::vector<Breakable> breakables;
    std::vector<ChainFloor> chainFloors;
    std::vector<nu::PhysicsBodyId> bridgeBodies;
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
    void loadArenaOne();
    void buildTestingGround();
    // Arena II (game_comb.cpp)
    [[nodiscard]] bool inComb() const { return arenaMap_.arena == 2; }
    void swapLevel();
    /// The ink fall of Arena I ends here: he keeps his level, skills, curses and HP, and wakes in the puddle.
    void enterComb();
    /// Back to Arena I's world; nothing happens if he is in it.
    void leaveComb();
    void updateFall(float dt);
    void buildCombMap();
    /// Those that hang at the ends of the branches and still live.
    [[nodiscard]] int nestsLeft() const;
    /// Counts the nests; when the last is gone the way to Velmora opens.
    void updateCombWay();
    void openWayToQueen();
    /// The jump into the drop, once the storm is gone from it.
    void updateDrop();
    /// Nothing is built beyond Velmora yet: he falls, and that is the end of it.
    void endRun();
    void createLavaMeshes(nu::MeshFactory& factory);
    /// Everything that follows the map's terrain: surface, ground meshes, colliders, objects
    /// snapped onto the surface, prop colliders, navigation grid. On play entry / editor exit.
    void rebuildWorld();
    /// Map editor: only what is drawn (ground and pieces), cheap enough while dragging.
    void rebuildTerrainVisuals();
    /// Sets every placed object's y to the surface under it.
    void snapMapToTerrain();
    void rebuildMapCollisions();
    void bakeNavGrid();
    // Breakable props (game_breakables.cpp)
    /// How a placed prop is drawn now: leaning, cracked or down to its pile.
    [[nodiscard]] PropPose propPose(size_t index) const;
    /// Gives a prop the bodies that match its state (again).
    void addPropBodies(size_t index);
    void rebuildObstacles();
    /// Everything stands again (a new run).
    void restoreProps();
    void clearShards();
    /// The prop a shot hit: from the body, or a bone pile under the point. -1: none.
    [[nodiscard]] int propAt(const nu::Vec3& position, uint64_t userData) const;
    /// `power` hits on a prop from `dir`; does nothing to what does not break. `his`: Scoriath's doing, which angers a Scavenger Brute near it.
    void strikeProp(size_t index, int power, const nu::Vec3& dir, bool his = true);
    void payForBreaking(const MapObject& obj);
    // XP on its way to him (game_xp.cpp)
    /// Shows `xp`, already counted, coming to him out of the dead `enemy`, or (-1) out of the pieces up to `reach` from `at`.
    void releaseXp(int xp, int enemy, const nu::Vec3& at, float reach = 0.0f);
    [[nodiscard]] nu::Vec3 xpPoint(const XpSource& source);
    void updateXpTrails(float dt);
    void drawXpTrails(nu::RenderScene& scene, const SpriteView& sprites);
    void strikePropsAround(const nu::Vec3& center, float radius, float height, int power);
    void strikeUrnsAhead(const nu::Vec3& feet, const nu::Vec3& dir, float reach);
    /// It is gone: bodies, paths and sounds go with it.
    void clearProp(size_t index);
    void breakProp(size_t index, const nu::Mat4& at, const nu::Vec3& dir, const nu::Vec2& swing);
    void updateBreakables(float dt);
    void drawShards(nu::RenderScene& scene);
    /// `--probe 1` (dev): casts down over everything walkable and logs holes and steps that do
    /// not match the surface height the game uses.
    void probeGround();
    /// `--probe 1` too: where he or an enemy gets in and never out again (game_probe.cpp).
    void probeTraps();
    void probeChains();
    /// `--shotview`: a picture of what shots hit from the camera (PPM).
    void writeShotView(const std::filesystem::path& path);
    /// Enemies: move by `delta` (x, z) where the nav grid allows, sliding along walls; feet on the surface.
    void moveEnemy(Enemy& enemy, const nu::Vec3& delta);
    // Enemy navigation (game_enemy_ai.cpp)
    /// Points the enemy's path at `goal`: a straight line when it is walkable, else A* (within
    /// this tick's budget). Keeps the current path while it is fresh and the goal hasn't moved.
    void steerTo(Enemy& enemy, const nu::Vec3& goal);
    /// Walks the current path at `speed`, pushed apart from other enemies. False once it has
    /// arrived (or has no path).
    bool followPath(Enemy& enemy, float speed, float dt);
    /// Push away from nearby enemies (x, z), 0 when nobody is close.
    [[nodiscard]] nu::Vec3 separationPush(const Enemy& enemy) const;
    /// Down off the ledge it stands on, to `below` (x, z).
    void beginLeap(Enemy& enemy, nu::Vec2 below);
    /// True while the jump has it: nothing else moves it.
    bool updateLeap(Enemy& enemy, float dt);
    void landEnemy(Enemy& enemy);
    /// Bodies that overlap are moved apart (after the AI step).
    void separateEnemies();
    // Body against body (game_bodies.cpp)
    [[nodiscard]] bool inHisWay(const Enemy& enemy);
    [[nodiscard]] BodyContact bodyOf(const Enemy& enemy) const;
    /// He stands right against it.
    [[nodiscard]] bool leansOn(const Enemy& enemy);
    /// His dash would end inside a heavy body, or has not left it yet.
    [[nodiscard]] bool dashingThrough();
    nu::Vec3 walkAmongEnemies(const nu::Vec3& velocity, float dt);
    void enemiesGiveWay(float dt);
    void faceToward(Enemy& enemy, const nu::Vec3& dir, float dt);
    /// One step of a body with weight (archetype turnRate): turns towards `dir` and runs along its facing.
    void stride(Enemy& enemy, const nu::Vec3& dir, float speed, float dt, float turn = 1.0f);
    /// Would a spit from an enemy standing at `feet` reach his chest (the arc is clear of walls,
    /// columns, terrain and props)?
    [[nodiscard]] bool spitArcClear(const Enemy& enemy, const nu::Vec3& feet);
    /// A stooping Imp's mouth reaches past its body: where stone stands in between, the last free point before it.
    [[nodiscard]] std::optional<nu::Vec3> stoneBeforeMouth(const nu::Vec3& feet, const nu::Vec3& mouth);
    /// Ranged enemies: hold range and spit when there is a shot, otherwise move to get one.
    void updateRangedAi(Enemy& enemy, float dt);
    /// Picks a spot near him from which the enemy has a clear shot and that it can walk to
    /// (sets the path). False if none was found.
    bool pickVantage(Enemy& enemy);
    /// Melee enemies: run him down (from a flank while far), wind up when close, lunge.
    void updateMeleeAi(Enemy& enemy, float dt);
    void updateLunge(Enemy& enemy, float dt);
    // The Scavenger Brute (game_scavenger.cpp)
    /// He has hurt it, or broken something near it: it hunts him now.
    void provoke(Enemy& enemy);
    void angerScavengers(const nu::Vec3& at);
    /// The nearest prop he would like to keep, -1: none.
    /// Leaves him be until provoked.
    [[nodiscard]] bool neutral(const Enemy& enemy) const { return archetype(enemy).neutral && !enemy.hunter; }
    [[nodiscard]] int findKeepsake(const Enemy& enemy) const;
    /// Where he can stand and reach it, if anywhere.
    [[nodiscard]] std::optional<nu::Vec2> standBeside(const Enemy& enemy, const MapObject& prop) const;
    /// Walks up to a prop, reaches for it, breaks it. False while he has none in mind.
    bool updateScavenging(Enemy& enemy, float dt);
    /// One of Scoriath's shots hits `enemy`: the coffin may be in the way, or comes up now.
    void takeShot(Enemy& enemy, float damage, const nu::Vec3& at, const nu::Vec3& dir, bool applyBurn);
    /// True while the coffin is on its way up or down: he stands.
    bool updateShield(Enemy& enemy, float dt);
    // The walking sludge of Arena II (game_walking_sludge.cpp)
    void updateSludge(Enemy& enemy, float dt);
    /// Once, when it comes into the world, by whatever way: it hangs itself from the ceiling over it or the wall beside it.
    void settleSludge(Enemy& enemy);
    void updateSludgePerch(Enemy& enemy, const nu::Vec3& him, float dt);
    void updateSludgeGround(Enemy& enemy, const nu::Vec3& him, float dt);
    void beginSludgeBlow(Enemy& enemy, SludgeBlow blow);
    /// Wind-up, blow and recovery; false while it is doing none of them.
    bool updateSludgeBlow(Enemy& enemy, const nu::Vec3& him, float dt);
    void strikeWithSludge(Enemy& enemy, float damage, const nu::Vec3& at);
    void landClub(Enemy& enemy);
    /// Off it goes, to come down at `at` or as near as there is ground.
    void startSludgeFall(Enemy& enemy, const nu::Vec3& at);
    void updateSludgeFall(Enemy& enemy, float dt);
    bool dripFrom(Enemy& enemy, float amount, float size);
    /// Is there nothing between its tentacle and `at`, and is it near enough?
    [[nodiscard]] bool sludgeReaches(const Enemy& enemy, const nu::Vec3& at);
    [[nodiscard]] nu::Vec3 sludgeRefuge(const Enemy& enemy, const nu::Vec3& him);
    [[nodiscard]] SurfaceCast surfaceCast();
    // The Unbound Wardens (game_wardens.cpp)
    void updateWardenAi(Enemy& enemy, float dt);
    /// What runs on whatever he is doing: cooldowns, the glow of the lantern, the fire on the survivor.
    void tickWarden(Enemy& enemy, float dt);
    void updateWardenRoar(Enemy& enemy, float dt);
    void updateAxe(Enemy& enemy, float dt);
    void startSwing(Enemy& enemy);
    bool tryKick(Enemy& enemy);
    void updateLantern(Enemy& enemy, float dt);
    void looseFlame(Enemy& enemy, int index, int count);
    void steerFlame(Projectile& flame, float dt);
    /// A shot of his that a raised lantern has hold of. True once it is swallowed.
    [[nodiscard]] bool drawIntoLantern(Projectile& shot, float dt);
    /// The other twin, if he lives.
    [[nodiscard]] Enemy* brotherOf(const Enemy& warden);
    /// The glass of his lantern (world).
    [[nodiscard]] nu::Vec3 lanternOf(const Enemy& warden) const;
    void drawWardenLights(nu::RenderScene& scene, const SpriteView& sprites) const;
    /// Throws him `metres` along the flat `dir`; for `seconds` he can do nothing. Not through his barrier.
    /// Nothing holds him that a boot cannot break: not the eruption, not a finisher, not a fall he is still in.
    [[nodiscard]] bool canBeThrown() const;
    [[nodiscard]] bool helpless() const { return player_.caughtBy >= 0 || player_.knock.active() || player_.bonds.active() || player_.toll.active(); }
    void breakOff();
    void knockPlayerDown(const nu::Vec3& dir, float metres);
    void landKick(Enemy& enemy);
    /// The way nearest to `away` on which there is room to be thrown `metres`; failing that, the one with the most.
    [[nodiscard]] nu::Vec3 openWay(const nu::Vec3& away, float metres);
    /// The fire his blade drags through the air, from `before` to `now` seconds into the swing; `from`: where he stood.
    void trailAxe(Enemy& enemy, const nu::Vec3& from, float before, float now);
    void updateKnockdown(float dt);
    // The chain snare (game_snare.cpp)
    [[nodiscard]] bool snareInAir() const;
    [[nodiscard]] bool maySnare(const Enemy& enemy, const Enemy* brother);
    /// Alone, behind his lantern, with Scoriath far away: he lowers it for the snare.
    [[nodiscard]] bool wantsToThrow(const Enemy& enemy) const;
    void startSnare(Enemy& enemy);
    void updateSnareThrow(Enemy& enemy, float dt);
    void looseSnare(Enemy& enemy);
    void updateSnares(float dt);
    void strikeWithSnare(Snare& snare, const nu::Vec3& at, const nu::Vec3& dir);
    /// `dir`: the way it flew.
    void bindPlayer(const nu::Vec3& dir);
    void updateBonds(float dt);
    void burstBonds();
    /// The chains are off him and out of the air, without a sound.
    void dropBonds();
    void flingLink(const nu::Mat4& at, bool ball, const nu::Vec3& velocity, float heat);
    void shatterSnare(const nu::Vec3& at, const nu::Vec3& velocity, float heat);
    // ...and how it looks (game_snare_fx.cpp).
    void loadBonds();
    /// The ring of the snare a Warden whirls (world), as updated or as `drawn`.
    [[nodiscard]] std::optional<nu::Vec3> snareRing(size_t index, bool drawn) const;
    /// The air its balls cut from `before` to `now` into the throw.
    void trailWhirl(Enemy& enemy, float before, float now);
    /// Struck down or off his feet while it is in his hand: it flies on a little and falls to pieces.
    void loseSnare(Enemy& enemy);
    /// Every link on Scoriath.
    struct BoundChain {
        std::vector<nu::Mat4> links;
        std::vector<nu::Mat4> balls;
        std::optional<nu::Mat4> ring;
    };
    [[nodiscard]] BoundChain boundChain(bool drawn) const;
    void drawSnares(nu::RenderScene& scene);
    /// The end of a MeleeSlam: one blow along its lungeDir.
    void slamDown(Enemy& enemy);
    void drawEnemy(nu::RenderScene& scene, size_t index);
    void drawWardenDen(nu::RenderScene& scene) const;
    /// Ticks run at 60 Hz and frames faster: frames draw everything that moves between the last two
    /// ticks. holdTick() starts a tick (what was current is now the previous state).
    void holdTick();
    /// Sets renderAlpha_ and puts the third-person camera where this frame sees from.
    void beginInterpolatedView(float alpha);
    [[nodiscard]] nu::Vec3 playerRenderPosition();
    /// What the third-person camera looks at in the drawn frame: him, eased over stairs.
    [[nodiscard]] nu::Vec3 cameraTarget();
    /// Dev overlay (`--aidebug`): paths and AI state markers.
    void drawAiDebug(nu::RenderScene& scene);
    void loadEnvModels();
    [[nodiscard]] SceneryModels sceneryModels() const;
    void setupHotReload();
    /// tuning.json: the source tree in dev builds (so edits need no build), else data/.
    [[nodiscard]] std::filesystem::path tuningPath() const;
    /// Loads tuning.json into tuningBase_; on a reload also applies it to the running game.
    void loadTuningFile(bool reload);
    /// skill_tree.json, found like tuning.json.
    [[nodiscard]] std::filesystem::path skillTreePath() const;
    void loadSkillTreeFile(bool reload);
    /// Rebuilds tuning_ (tuningBase_ plus the owned nodes' effects) and the skill flags, and
    /// applies a changed max HP / clip to the running game. `keepHpFraction`: a tuning reload
    /// keeps the bar's fraction; an unlock adds the extra max HP to his HP.
    void refreshSkills(bool keepHpFraction);
    [[nodiscard]] bool hasSkill(SkillFlag flag) const { return skillFlags_[static_cast<size_t>(flag)]; }
    /// Lava wave charges he can hold (2 with Twin Flow).
    [[nodiscard]] int waveMaxCharges() const;
    /// Pyroclasm: the heavy shot bursts at `center`; `skip` (the enemy it hit) takes no blast.
    /// How big a shot of his looks: 1 = a plain fireball.
    [[nodiscard]] float shotPower(const Projectile& shot) const;
    void pyroclasmBlast(const nu::Vec3& center, const Enemy* skip);
    /// Cinder Rush: hits enemies the dash is passing through (once each per dash).
    void updateCinderRush();
    void loadUiArt();
    void destroyUiArt();
    void applySettings();
    /// Pushes settings_.controls to the engine (move keys) and rebuilds the HUD key labels.
    void applyControls();
    [[nodiscard]] bool actionDown(Action action);
    [[nodiscard]] bool actionPressed(Action action);
    [[nodiscard]] bool consumeActionPressed(Action action);
    void applyVolumes();
    // Audio (sound events, loops, listener, footsteps)
    [[nodiscard]] std::filesystem::path audioRoot() const;
    void rescanSounds();
    void restartWorldLoops();
    void updateAudio(float dt);
    void updateFootsteps();
    /// The vale's own sound in the cutscenes, and what it keeps quiet meanwhile.
    void updateValeAudio();
    // Player model (player_animator.hpp)
    [[nodiscard]] PlayerAnimInput playerAnimInput();
    /// `struck`: a hitstop tick. His legs carry him on with the camera, his blow hangs.
    void updatePlayerAnimation(float dt, bool struck = false);
    void drawPlayer(nu::RenderScene& scene);
    void openSettings(AppScreen returnScreen);
    void closeSettings();
    void enterMainMenu();
    void enterMapEditor();
    void leaveMapEditor(bool save);
    void startPlay();
    void startIntro();
    /// He lies where he is and gets up; then he has control.
    void beginWake(float yaw);
    void updateIntro(float dt);
    /// World point under the crosshair (enemy, prop, ground or far point) that shots aim at.
    [[nodiscard]] nu::Vec3 crosshairAimPoint();
    void playUiBack();
    /// Menu hover / confirm sounds from ImGui's hovered widget; call once per frame after the UI.
    void updateUiSounds();
    void pollIntroSkip(); ///< fixed step: Space / E / Enter skip the intro (latched presses)
    void finishIntro();
    void drawIntroOverlay();
    void startCutscene(CutsceneKind kind);
    /// One tick of the scene and of the world around it.
    void updateCutscene(float dt);
    void skipCutscene();
    void finishCutscene();
    /// The scene as it is `back` seconds before the last tick.
    [[nodiscard]] CutsceneFrame cutsceneFrame(float back);
    void applyCutsceneView(float back);
    void drawCutsceneOverlay();
    /// Dev starts: the gate already going down (or down), no scene.
    void devOpenGate(bool open);
    /// Ember-crack brightness for Scoriath (multiplies his emissive map): breathing, flares, low-HP dim.
    [[nodiscard]] float emberScale() const;
    void pauseGame();
    void resumeGame();
    void killPlayer();
    // Death (game_death.cpp)
    void beginDeath();
    void updateDeath(float dt);
    void advanceDeathScreen(float dt);
    void skipDeath(); ///< The screen comes up at once, but his fall is not cut.
    [[nodiscard]] bool deathMenuUp() const;
    [[nodiscard]] float deathGlow() const; ///< What is left of his fire, 0..1.
    [[nodiscard]] nu::PointLight deathLight();
    void applyDeathView(float alpha);
    /// `back`: how far behind his feet the middle of him comes to lie.
    void layOnGround(PlayerAnimInput& in, float back) const;
    void resetEncounter();
    /// Nothing is in the air or under way any more, and he stands at the level's spawn, looking along `yaw`.
    void clearBoard(float yaw);
    void syncEnemiesFromMap();
    // Encounter (game_encounter.cpp)
    void resetEncounterState();
    // The way through the level (game_journey.cpp)
    void resetJourney();
    [[nodiscard]] const MapObject* drawbridge() const;
    [[nodiscard]] nu::Mat4 bridgePose(float down) const;
    void setBridge(bool down);
    [[nodiscard]] nu::Vec3 leafRing(const TollChain& chain, float down) const;
    [[nodiscard]] ChainFloor floorUnder(const HangingChain& chain);
    void updateBridgeChains(float dt);
    void settleBridgeChains();
    void bridgeBeats(float before, float now);
    void bridgeLands();
    /// Every chain is broken, but the bridge has not come down yet.
    [[nodiscard]] bool bridgeWaits() const;
    void updateTolls(float dt);
    /// Greets him in new places and starts waves. True once the last place's are over.
    bool updatePlaces();
    void startPlaceWave(int place);
    /// Dev: as if he had cleared every place before this one.
    void finishPlaces(int before);
    [[nodiscard]] int placeHere();
    [[nodiscard]] bool nearPlace(int place, const nu::Vec3& p, float margin) const;
    [[nodiscard]] int aliveIn(int place) const;
    [[nodiscard]] bool noticesHim(const Enemy& enemy, float distance);
    [[nodiscard]] bool losesHim(const Enemy& enemy, float distance);
    void alarmPack(const Enemy& fallen);
    [[nodiscard]] const char* journeyGoal() const;
    void drawJourney(nu::RenderScene& scene);
    void updateEncounter(float dt);
    /// Somebody is in this husk, and still would come out.
    [[nodiscard]] bool huskHolds(size_t object) const;
    /// Where an enemy of this place can come from: the full husks or the crevices, the nearest to him first.
    [[nodiscard]] std::vector<size_t> entrances(MapObjectKind kind, int place);
    void scheduleArrivals(int count);
    void updateArrivals(float dt);
    void updateHusks(float dt);
    /// The chains across the den's mouth: the twins tear them down on their way out.
    void updateDenChains(float dt);
    void emergeBeats(const Enemy& warden, float t);
    void rattleHusk(size_t object, float strength);
    Enemy& spawnHunter(EnemyType type, const nu::Vec3& position, float yaw, int place);
    void bringOutWardens();
    // Swarmers and nests (game_swarm.cpp, swarm.hpp). Both return the index in enemies_ and may move that list.
    /// A nest on the ground at `position`: asleep until he comes near or hurts it. All it needs to be part of an arena.
    size_t spawnNest(const nu::Vec3& position, float yaw, int place);
    /// One out of a hole at `mouth` along `way`; `crawl` > 0: on the ground there, crawling for so many seconds first.
    size_t spawnSwarmer(int nest, const nu::Vec3& mouth, const nu::Vec3& way, float crawl, bool pays);
    [[nodiscard]] int swarmOf(int nest) const; ///< Of its swarmers, those that live.
    void updateSwarm(float dt);
    void updateNest(size_t index, float dt);
    void updateSwarmer(Enemy& enemy, float dt);
    void burstNest(const Enemy& nest);
    /// One of his shots hit it: what flies off it, and which way that throws it.
    void strikeSwarm(Enemy& enemy, float damage, const nu::Vec3& at, const nu::Vec3& dir);
    void clearSwarm();
    // Velmora (game_velmora.cpp, velmora.hpp)
    struct QueenHit {
        float t = 0.0f;
        int eye = -1; ///< -1: only her shell.
    };
    /// Asleep and whole.
    [[nodiscard]] Enemy restingVelmora() const;
    void spawnVelmora();
    void clearVelmora();
    /// Null when she is not in this map.
    [[nodiscard]] const Enemy* velmora() const;
    [[nodiscard]] std::optional<QueenHit> shotAtVelmora(const Enemy& her, const nu::Vec3& from, const nu::Vec3& dir, float radius) const;
    /// What is left of `amount` when it gets through to her; moves `at` to where it struck her.
    [[nodiscard]] float hurtVelmora(Enemy& her, float amount, nu::Vec3& at);
    void burstEye(Enemy& her, size_t eye, const nu::Vec3& at);
    void beginQueenMove(Enemy& her, QueenMove move);
    void chooseQueenMove(Enemy& her);
    void updateVelmora(Enemy& her, float dt);
    void updateQueenBlow(Enemy& her, float before);
    void markHim(Enemy& her);
    [[nodiscard]] bool scytheReaches(QueenMove move, const nu::Vec3& at) const;
    void queenStrikes(Enemy& her, const nu::Vec3& at, float radius, float damage);
    void queenHits(Enemy& her, float damage, const nu::Vec3& from, float shove);
    [[nodiscard]] int velmoraPlace() const;
    /// Those who kneel before her and have not been emptied or broken.
    [[nodiscard]] int soulsLeft() const;
    void drinkSoul(Enemy& her);
    void callBolt(const nu::Vec3& at);
    void updateBolts(float dt);
    void drawVelmora(nu::RenderScene& scene, const SpriteView& sprites);
    void updateSwarmSound();
    void setGateClosed(bool closed);
    /// How far the gate is down in this frame, between two ticks.
    [[nodiscard]] float gateShown() const;
    void showBanner(const char* title, const char* sub, float seconds);
    void keepEnemyOnGround(Enemy& imp);
    void devClearArena();
    void drawEncounterFx(nu::RenderScene& scene);
    [[nodiscard]] int waveCount() const;
    [[nodiscard]] bool exitOpen() const;
    [[nodiscard]] float valeLeft() const; ///< How much of Sun-Glint Vale still stands behind the wall (1 .. 0). None in the editor.
    /// How far (m, up to `maxDistance`) something hugging the ground gets from `start` along the
    /// flat `dir`: it climbs steps and ramps, flows down drops, and stops at walls, terrace edges
    /// and the island's edge (props do not stop it).
    [[nodiscard]] float groundReach(const nu::Vec3& start, const nu::Vec3& dir, float maxDistance) const;
    void killEnemy(Enemy& imp);
    /// Sound, toast and embers for the levels `gain` crossed (the wallet is already paid).
    void onLevelUp(const ProgressionGain& gain);
    /// Capsule centre for a fresh start / retry: on the ground under the map's spawn marker.
    [[nodiscard]] nu::Vec3 spawnPosition() const;
    void pickEnemyRoamTarget(Enemy& imp);
    void tryFireProjectile();
    void tryLavaWave();
    void releaseLavaWave(const WaveWindup& cast);
    void burstLava(const nu::Vec3& at, const nu::Vec3& direction);
    /// Sparks in every direction where his fists meet.
    void burstSparks(const nu::Vec3& at);
    /// Molten rock and chunks of crust thrown up out of the ground; `power` 1 = a man high.
    void eruptGround(const nu::Vec3& at, const nu::Vec3& direction, float power);
    void updateLavaWaves(float dt);
    void drawLavaWaves(nu::RenderScene& scene);
    /// The enemy can't attack for `seconds`: a wind-up is cancelled, a lunge cut short. True if
    /// it was winding up or lunging.
    bool staggerEnemy(Enemy& enemy, float seconds);
    /// A scorch mark on flat ground (the lava wave's path); same pool as shot marks.
    void addScorchMark(const nu::Vec3& position, float radius);
    void tryDash();
    /// `--autoability`: uses the abilities whose time has come.
    void runDevAbilityPlan(float dt);
    /// Steers and drives the sprint-dash (before the character moves); ends it at a wall or the shore.
    void updateDash(float dt);
    void endDash(const char* why);
    [[nodiscard]] bool dashActive() const { return player_.dashTimer > 0.0f; }
    /// Dash speed now: full burst, easing back to a run over the last 30 %.
    [[nodiscard]] float dashSpeedNow();
    /// A scorch patch (burns and slows enemies). `duration` < 0: the scorch trail's. `molten`:
    /// laid by the lava wave (Molten Wake).
    [[nodiscard]] nu::Vec3 groundUnder(const nu::Vec3& at) const;
    void layScorch(const nu::Vec3& at, float duration = -1.0f, bool molten = false);
    void tryBarrier();
    void tryUltimate();
    void tryReload();
    void onBarrierExpired(bool broken);
    void triggerBarrierNova();
    void beginEnemyWindup(Enemy& imp);
    void triggerHitFeel(bool heavy);
    /// Shake, dips and the widening view, on the drawn picture only (camera_feel.hpp).
    void applyCameraFeel(float alpha);
    void logCamera(const nu::Camera& aim);
    void updateHitFeel(float dt);
    /// Pulls the third-person camera in front of walls, terraces and columns behind Scoriath.
    void updateCameraCollision(float dt);
    void updatePlayerMoveSpeed();
    void toggleSkillTree();
    void closeSkillTree();
    /// The character's passive, always on: a card beside the tree.
    float drawPassiveCard(ImDrawList* dl, ImVec2 at, float width, float s, float time); ///< Returns where it ends.
    /// What a node does, with the live numbers: a card beside `spot`, `clear` away from it.
    void drawSkillDetail(ImDrawList* dl, int node, SkillUnlock state, ImVec2 spot, float clear, float s);
    /// Buys skillTree_.nodes[node] if it can be bought (skill_tree.hpp).
    void tryUnlockSkill(int node);
    void updateCombat(float dt);
    void updateEnemyAi(float dt);
    void updateEnemyAiOne(Enemy& imp, float dt);
    void updateProjectiles(float dt);
    /// Embers / ink, a decal, a light flash and a sound by material where a shot hits the world.
    void spawnImpact(const nu::Vec3& position, const nu::Vec3& normal, Surface surface, ProjectileOwner owner);
    /// The pool whose ink stands over `position` (its height is ignored beyond a step or so).
    [[nodiscard]] std::optional<InkSheet> inkPoolAt(const nu::Vec3& position) const;
    /// What a shot that hit a body with `bodySurface` at `position` actually struck: the ground
    /// inside an ink pool is Ink, next to a bone pile is Bone.
    [[nodiscard]] Surface shotSurfaceAt(const nu::Vec3& position, const nu::Vec3& normal, Surface bodySurface) const;
    void updateZonesAndBurns(float dt);
    void updateVfx(float dt);
    void updateDamageNumbers(float dt);
    void updateNextLevelTrigger();
    void updateMapEditor(float dt);
    void damageEnemy(Enemy& imp, float amount, const nu::Vec3& hitPos, bool applyBurn = false);
    void damagePlayer(float amount, const nu::Vec3& hitPos);
    /// An enemy attack reaches him: the barrier takes it while it is up, else damagePlayer.
    /// `source`: enemies_ index of the attacker, or -1 (Returning Fire answers it).
    void hitPlayer(float amount, const nu::Vec3& hitPos, int source = -1);
    void spawnEnemySpit(Enemy& imp);
    /// It never stops running out of an Imp's mouth, and pours while it heaves.
    void droolSludge(float dt);
    void spawnDamageNumber(const nu::Vec3& worldPos, float amount);
    // Curses: the rules in curses.hpp, what they do in game_curses.cpp
    [[nodiscard]] std::filesystem::path cursePath() const;
    void loadCurseFile(bool reload);
    /// None on the ground but those of the level, nothing under way (a new run).
    void resetCurses();
    /// `--items id:rank,...`, `--itemseed n`.
    void devCurses();
    void updateCurses(float dt);
    void updateCurseDrops(float dt);
    /// F, 1 and 2.
    void useCurseKeys(float dt);
    void useCurse(int slot);
    void takeNearCurse();
    void burnCurse(const HeldCurse& stone, const nu::Vec3& at);
    void dropCurse(HeldCurse stone, const nu::Vec3& from, const nu::Vec3& toward);
    /// By chance: out of whatever he killed or broke.
    void curseFrom(float chance, float luck, const nu::Vec3& at);
    void curseOnKill(const Enemy& enemy);
    void curseOnBreak(MapObjectKind kind, const nu::Vec3& at, bool his);
    /// A shot of his hits `target`: what it does after the Fifth Stroke.
    [[nodiscard]] float strokeDamage(float damage, bool& fifth);
    void linkShot(const Enemy& target, float damage, const nu::Vec3& at);
    /// What a blow leaves of itself, after the River's Crust.
    [[nodiscard]] float crustDamage(float amount);
    /// It would kill him: true if the Unfinished Sentence keeps him.
    [[nodiscard]] bool sentenceSpares();
    [[nodiscard]] int curseRank(Curse v) const { return rankOf(run_.curses, v); }
    [[nodiscard]] float huntPace() const; ///< 1 or more: the Endless Hunt.
    [[nodiscard]] float thirstPower() const; ///< 1 or more: the Sinner's Thirst.
    [[nodiscard]] float sunkLoss() const; ///< HP he has lost within the Sunk Pan's window.
    /// Whom this enemy goes for (a capsule's middle): him, or the husk he left behind.
    [[nodiscard]] nu::Vec3 quarry(const Enemy& enemy);
    [[nodiscard]] bool fooled(const Enemy& enemy);
    void strikeDecoy(const nu::Vec3& from);
    void endDecoy();
    void curseBlast(const nu::Vec3& center, float radius, float damage, int spared);
    void flashCurse(Curse v);
    void noteCurse(std::string text);
    [[nodiscard]] CurseDrop* curseNear();
    void drawCurses(nu::RenderScene& scene, const SpriteView& sprites);
    void drawCurseHud();
    void drawCursePrompt(ImDrawList* dl, float s);
    /// Under the passive card of the hub: every place on him. Returns the one pointed at; `spot` becomes its middle.
    std::optional<CurseSlot> drawCursePanel(ImDrawList* dl, ImVec2 min, ImVec2 max, float s, ImVec2& spot);
    /// All there is to know about the one in `slot`, beside `spot`.
    void drawCurseDetail(ImDrawList* dl, CurseSlot slot, ImVec2 spot, float s);
    // Finisher (game_finisher.cpp)
    /// enemies_ index of the Imp the button would finish now, -1: none.
    [[nodiscard]] int finisherTarget();
    void tryFinisher();
    /// Before he moves, after updateDash: the charge, then rooted to the spot.
    void driveFinisher();
    /// After he moved, before the enemies do: the beats of the clips, the kill, the HP.
    void updateFinisher(float dt);
    /// After both are posed: the Imp's throat stays in his hand.
    void pinFinisherTarget();
    /// Lets go of the Imp: blocked, or he died. No HP unless the blow had landed.
    void abortFinisher(const char* why);
    void burstImp(const nu::Vec3& at, const nu::Vec3& dir, int count, bool burning = true);
    void emitDrainEmbers(const nu::Vec3& from, int count, float seconds = 0.42f);
    void updateDrainEmbers(float dt);
    void drawFinisherFx(nu::RenderScene& scene);
    void updateFinisherView(float dt);
    void applyFinisherView(float alpha);
    // Breaking a toll stone by hand (game_toll_break.cpp)
    /// Map object of the toll stone the Interact key would break now, -1: none.
    [[nodiscard]] int tollTarget();
    void startTollBreak(int object);
    /// With driveFinisher: the walk up to it, then rooted to the spot.
    void driveTollBreak();
    /// After updateFinisher: the key, the beats of the clip, the burst.
    void updateTollBreak(float dt);
    void crumbleToll(size_t index, int count, float force);
    void throwTollPiece(const EnvArt::Shard& piece, const nu::Vec3& at, const nu::Quat& turn, float scale, const nu::Vec3& velocity);
    /// It bursts on all sides. `him`: the flat way to him, which the pieces go round. `his`: as in strikeProp.
    void breakAnchor(size_t index, const nu::Vec3& him, bool his);
    /// The stone he has his hands in.
    void drawTollStone(nu::RenderScene& scene, const nu::Mat4& at) const;
    /// What it stood on goes down into the blast while the rubble comes up out of it.
    void drawTollFoot(nu::RenderScene& scene, const MapObject& obj, float age) const;
    /// How brightly the seals of this anchor glow, 1 as always.
    [[nodiscard]] float tollRunes(size_t anchor) const;
    /// The broken faces of one of its pieces, going cold.
    void drawTollFaces(nu::RenderScene& scene, const std::string& shard, const nu::Mat4& world, float age) const;
    void updateTollView(float dt);
    void applyTollView(float alpha);
    void drawTollPrompt();
    void drawMainMenu();
    void drawPauseMenu();
    void drawDeathMenu();
    void drawSettingsMenu();
    /// Controls tab: waits for the press that becomes the new binding (see capturingAction_).
    void updateControlCapture();
    void cancelControlCapture();
    void drawMapEditorUi();
    void drawGameplayHud();
    [[nodiscard]] ui::HudModel buildHudModel();
    void drawSkillTreePanel();
    void updateMenuCamera(float dt);
    void updateScreenTransition();
    void drawScorchZones(nu::RenderScene& scene);
    void drawImpacts(nu::RenderScene& scene);
    void drawMapObjects(nu::RenderScene& scene, bool editorView);
    /// The stone rim of an ink pool of this radius (built on first use).
    [[nodiscard]] const std::vector<nu::DrawItem>& poolCurb(float radius);
    void drawAggroRadii(nu::RenderScene& scene);
    void applySceneMood(nu::RenderScene& scene);
    /// Arena I itself: the ground, the wall, the vale and what stands about.
    void drawArenaOne(nu::RenderScene& scene, const SpriteView& sprites, bool menu);

    [[nodiscard]] bool isSimulating() const;
    [[nodiscard]] bool barrierActive() const;
    [[nodiscard]] bool ultActive() const;
    /// Between the key and the end of the pose: he does nothing else and nothing hurts him.
    [[nodiscard]] bool ultCasting() const;
    void eruptUltimate();
    /// What is under his feet now, and what coming down or sinking into it does (after the physics step).
    void updatePlayerFooting(float dt);
    [[nodiscard]] nu::Vec3 playerFeet();
    [[nodiscard]] float currentFireInterval() const;
    [[nodiscard]] float currentReloadDuration() const;
    [[nodiscard]] float currentFireDamage() const;
    [[nodiscard]] float gui() const;
    [[nodiscard]] float enemyMoveMultiplier(const Enemy& imp) const;
    [[nodiscard]] const EnemyArchetype& archetype(EnemyType type) const;
    [[nodiscard]] const EnemyArchetype& archetype(const Enemy& enemy) const { return archetype(enemy.type); }
    [[nodiscard]] nu::Vec3 playerFlatForward();
    [[nodiscard]] nu::Vec3 playerFlatMoveDir();
    [[nodiscard]] std::filesystem::path arenaMapPath() const;
    /// World ray through a screen point (map editor).
    void screenRay(float screenX, float screenY, nu::Vec3& origin, nu::Vec3& dir);
    /// Map editor: rebuilds the nav overlay mesh from nav_.
    void rebuildNavOverlay();
    void drawEditorTerrainHighlight(nu::RenderScene& scene);

    AppScreen screen_ = AppScreen::MainMenu;
    AppScreen settingsReturn_ = AppScreen::MainMenu;
    SettingsTab settingsTab_ = SettingsTab::General;
    GameSettings settings_{};
    bool skillTreeOpen_ = false;
    std::optional<EnemyType> testEnemy_;
    bool testBoth_ = false; ///< Both Wardens at once: the round after the single one.
    void nextTestEnemy();
    ArenaMap arenaMap_{};
    int editorSelection_ = -3; // -2 spawn, -1 nextLevel, >=0 object, -3 none
    bool editorDragging_ = false;
    nu::Vec2 editorDragOffset_{};  ///< Selection position minus the grab point (x, z).
    float editorDragPlaneY_ = 0.0f; ///< Height of the plane the grab point moves on.
    bool editorTerrainDirty_ = false;
    bool editorNavDirty_ = false; ///< Rebuild prop bodies and walkability once the edit ends.
    float editorRebuildTimer_ = 0.0f;
    bool editorSnap_ = true;
    bool editorShowNav_ = false;
    nu::GpuMesh navOverlayMesh_{};
    MapObjectKind editorPlaceKind_ = MapObjectKind::Imp;

    EnvArt envArt_; ///< The arena's surfaces and model kit.
    MeshPool arenaMeshes_;
    MeshPool curbMeshes_;
    std::map<int, std::vector<nu::DrawItem>> poolCurbs_; ///< By radius, in 5 cm steps.
    nu::GpuMesh basaltMesh_{};
    nu::GpuMesh cubeMesh_{};
    nu::GpuMesh cylinderMesh_{};
    nu::GpuMesh playerMesh_{};
    nu::GpuMesh impMesh_{};
    nu::GpuMesh projectileMesh_{};
    ArenaGreybox arena_{};
    Vale vale_;
    Terrain terrain_{};
    MeshPool terrainMeshes_;
    ArenaGround ground_{};
    NavGrid nav_{};
    NavPathfinder pathfinder_;
    int aiPathBudget_ = 0;   ///< A* searches left this tick.
    int aiVantageBudget_ = 0; ///< Vantage searches left this tick.
    bool aiDebug_ = false;   ///< `--aidebug`: draw enemy paths and states.
    std::vector<nu::PhysicsBodyId> bridgeBodies_; ///< The drawbridge: a wall while it is up, its deck once it is down.
    std::vector<NavObstacle> navObstacles_;
    std::vector<nu::PhysicsBodyId> terrainBodies_;
    bool meshesReady_ = false;

    EnemyAnimator enemyAnim_;
    PlayerAnimator playerAnim_; ///< Scoriath; falls back to the capsule if the model is missing.
    /// Optional authored / CC0 replacements for prop stand-ins (models/env/<kind>.glb).
    std::array<std::optional<nu::ModelAsset>, static_cast<size_t>(MapObjectKind::Count)> envModels_{};
    nu::AssetHotReload hotReload_;

    std::vector<std::vector<nu::PhysicsBodyId>> mapBodies_; ///< Per object of arenaMap_.
    std::vector<Breakable> breakables_;                     ///< The same.
    std::vector<PropShard> shards_;
    float clatterWait_ = 0.0f; ///< Until the next piece of falling iron may ring.
    std::vector<Obstacle> obstacles_;
    nu::PhysicsBodyId gateBody_{};
    EncounterState encounter_{};
    DenChains denChains_;
    std::vector<ChainFloor> chainFloors_; ///< Under each of encounter_.tolls.
    std::filesystem::file_time_type builtMap_{}; ///< When the map the world stands on was saved.
    bool devNoFog_ = false;
    Cutscene cutscene_{};
    bool cutsceneHidesHim_ = false; ///< This frame's camera all but stands in him.
    AmbientMotes motes_;
    BodyFire bodyFire_;
    AbilityFx abilityFx_;
    SludgeFx sludge_;
    HiveFx hiveFx_;
    BileFx bile_;
    InkFx inkFx_;
    ImpactFx impactFx_;
    XpTrails xpTrails_;
    std::vector<XpSource> xpSources_;
    int xpPrizes_ = 0; ///< Counted, to tell one from the next.

    SoundBank sounds_;
    nu::SoundHandle ambienceLoop_ = 0;
    nu::SoundHandle musicLoop_ = 0;
    Loop musicPlaying_ = Loop::Count;
    nu::SoundHandle ultLoop_ = 0;
    nu::SoundHandle swarmLoop_ = 0;
    nu::SoundHandle valeLoop_ = 0;
    nu::SoundHandle valeFade_ = 0;
    std::vector<WorldLoop> worldLoops_; // braziers, ink pools
    nu::Vec3 lastStepPos_{0.0f};
    PlayerFooting footing_;
    float inkTear_ = 0.0f; ///< Seconds to the next splash of a dash through ink.
    float stepDistance_ = 0.0f;
    float hurtSoundCooldown_ = 0.0f;

    std::array<UiIcon, ui::kArtCount> uiArt_{};
    std::array<std::string, kActionCount> actionKeyLabels_{}; ///< Upper-case HUD badges, from the bindings.
    int capturingAction_ = -1;  ///< Settings → Controls: action waiting for a new key, or -1.
    bool captureArmed_ = false; ///< False until the click that started the capture is released.
    std::string controlsNotice_;

    std::vector<Enemy> enemies_{};
    /// Lightning about to strike, or just gone.
    struct QueenBolt {
        nu::Vec3 at{0.0f};
        float time = 0.0f;
        float delay = 1.0f;
        float seed = 0.0f;
    };
    std::vector<QueenBolt> bolts_;
    std::vector<nu::PhysicsBodyId> queenBodies_;
    std::array<nu::Vec3, 2> queenBlade_{}; ///< The scythe that sweeps, one tick ago.
    nu::Vec3 queenWind_{0.0f};             ///< It drags at him, m/s.
    float strayBolt_ = 0.0f;               ///< Seconds until lightning may strike at him again.
    int struckEye_ = -1;                   ///< The eye that the shot now being dealt with went into.
    int devQueenMove_ = -1;
    std::vector<nu::PhysicsBodyId> nestBodies_; ///< By index in enemies_: what stands in his way of a nest.
    std::vector<SwarmerState*> swarmRing_;      ///< Scratch of updateSwarm: those that circle him...
    std::vector<nu::Vec3> swarmAt_;             ///< ...and the middle of everyone in the air.
    int swarmDivers_ = 0;                       ///< Attack right now.
    std::vector<BodyContact> nearBodies_; ///< Scratch of walkAmongEnemies.
    Tuning tuningBase_{}; ///< As loaded from tuning.json.
    Tuning tuning_{};     ///< What plays: tuningBase_ with the owned skills applied (refreshSkills).
    SkillTree skillTree_{};
    SkillFlags skillFlags_{};
    SkillCallSeen skillSeen_{}; ///< As he left the tree.
    CurseBook curseBook_{};
    CursePlay cursePlay_{};
    std::mt19937 curseRng_{std::random_device{}()}; ///< Its own, so that a seed (`--itemseed`) gives the same finds however he fights.
    // Skill tree view (PLAYTEST #17): pan in pixels from the centre, zoom 0.6..1.8.
    nu::Vec2 skillPan_{0.0f, 0.0f};
    float skillZoom_ = 1.0f;
    bool skillDragging_ = false;
    int skillHoverNode_ = -1;
    float devGui_ = 0.0f;      ///< Dev (--gui): this scale instead of the one in the settings.
    int curseForceHover_ = -1; ///< Dev (--curseview): show what the hub says about this place, 0, 1 active, 2 .. passive.
    int skillForceHover_ = -1; ///< Dev (--skillview): show this node's tooltip without a pointer.
    int skillBurstNode_ = -1; ///< Node just bought: a ring bursts from it.
    float skillBurstTime_ = 0.0f;
    PlayerCombat player_{};
    RunState run_{}; ///< What the run carries (HP, Nox, skills, wave); reset on death.
    float hitstopTimer_ = 0.0f;
    CameraFeel cameraFeel_{};
    HitPacer hitPacer_{};
    CameraRise cameraRise_{};
    CameraReach cameraReach_{};
    float cameraTurn_ = 0.0f; ///< Degrees a second, smoothed.
    float cameraYaw_ = 0.0f;  ///< Last tick's.
    float fury_ = 0.0f;      ///< 0..1: how far the ultimate has him (it fades in and out).
    float blast_ = 0.0f;     ///< 1 at the eruption, gone in a second: the flash.
    float renderAlpha_ = 1.0f;
    float renderBack_ = 0.0f;    ///< Seconds before the last tick this frame shows (0 if the world stood still).
    bool worldMoved_ = false;    ///< The last tick ran the whole simulation (no hitstop, no menu).
    nu::Vec3 heldPlayerPos_{0.0f};
    std::ofstream camLog_; ///< Dev: `--camlog`.
    int devAutoAim_ = 0; ///< Dev: `--autoaim`.
    bool devUnhurt_ = false; ///< Dev: `--unhurt`: blows reach him and take nothing.
    nu::Camera viewCamera_;      ///< What the last frame was drawn from: the HUD projects with it.
    std::vector<Snare> snares_;
    std::vector<ChainBit> chainBits_;
    std::vector<std::vector<SkinPoint>> bondStrands_; ///< Where each chain lies on him (chr_scoriath_bonds.json).
    std::vector<Projectile> projectiles_;
    std::vector<Projectile> pendingProjectiles_; ///< Spawned during updateProjectiles; added after it.
    std::vector<ScorchZone> scorchZones_;
    std::vector<TrailParticle> trailParticles_;
    std::vector<ImpactParticle> impactParticles_;
    std::vector<ImpactDecal> impactDecals_;
    std::vector<ImpactFlash> impactFlashes_;
    std::vector<LavaWave> lavaWaves_;
    std::vector<DamageNumber> damageNumbers_;
    std::vector<DrainEmber> drainEmbers_;
    float finisherView_ = 0.0f; ///< How far the picture has swung to the finisher's side, 0..1.
    float heldFinisherView_ = 0.0f;
    float finisherDown_ = 0.0f; ///< How far it has tipped down to follow the slam, 0..1.
    float heldFinisherDown_ = 0.0f;
    float finisherViewTurn_ = 0.0f; ///< Degrees; 0: no room there, the camera stays behind him.
    float finisherViewTurnDown_ = 0.0f; ///< Degrees more for the slam, if there is room.
    float finisherViewLow_ = 0.0f; ///< Metres the camera drops while it lasts.
    nu::Vec3 finisherViewDir_{0.0f};
    float tollView_ = 0.0f; ///< How far the picture has swung to his side while he breaks a toll stone, 0..1.
    float heldTollView_ = 0.0f;
    bool tollViewRoom_ = false; ///< No: the camera stays behind him.
    float tollViewYaw_ = 0.0f;  ///< Degrees, where it looks from beside him...
    float tollViewTurn_ = 0.0f; ///< ...and how far that is from his aim.
    std::mt19937 rng_{std::random_device{}()};

    // Presentation-only state (UI animation, transitions, menu camera).
    ui::Hud hud_;
    float hitMarker_ = 0.0f;
    float levelToastTimer_ = 0.0f; ///< > 0 while "LEVEL n" shows (onLevelUp).
    int levelToastLevel_ = 0;
    char levelToastSub_[96]{};
    float menuTime_ = 0.0f;
    float screenTime_ = 0.0f;
    Death death_;
    float introTime_ = 0.0f;
    float wakeYaw_ = -90.0f; ///< Which way he faces as he gets up.
    Comb comb_;
    LevelWorld otherLevel_;  ///< The level he is not in.
    float fallTime_ = -1.0f; ///< Seconds into the ink fall, or down the drop of Arena II; < 0: he is in neither.
    float runOver_ = -1.0f;  ///< Seconds the last words of a run he came through have been on the screen; < 0: none.
    float abilityInputLockout_ = 0.0f; ///< > 0: ability / fire input ignored (just after the intro)
    bool requireFireRelease_ = false;
    float devAutoFire_ = 0.0f; ///< `--autofire secs` (dev): hold Fire this long, for scripted impact checks.
    int devSmashHits_ = 0; ///< `--smash hits,secs` (dev): strikes every breakable once.
    float devSmashTimer_ = 0.0f;
    float devSmashAgain_ = 0.0f;
    struct DevAbilityUse {
        std::string ability; ///< q, dash, dashleft, dashright, barrier, ult
        float at = 0.0f;     ///< Seconds of play.
    };
    [[nodiscard]] const Enemy* nearestEnemy(const nu::Vec3& to) const;
    std::vector<DevAbilityUse> devAbilityPlan_; ///< `--autoability` (dev): scripted ability checks.
    float devPlayTime_ = 0.0f;
    float devSteer_ = 0.0f; ///< -1 / +1: the scripted dash steers as if A / D were held.
    float viewZ_ = 0.0f;         ///< How far along the way out he is this frame.
    std::vector<float> devView_;  ///< `--cam` in play: x, y, z, yaw, pitch.
    std::vector<std::vector<float>> devViews_;
    std::vector<std::vector<float>> devTrail_; ///< `--walk x,z[,1];...` (dev): he goes there point by point; 1 takes a picture there, 2 puts him there.
    size_t devTrailAt_ = 0;
    float devTrailBest_ = 1.0e6f; ///< Nearest he has come to the next one ...
    float devTrailSlow_ = 0.0f;   ///< ... and for how long he has come no nearer.
    int devTrailStuck_ = 0;
    void followDevTrail(float dt);
    std::vector<float> devOrbit_; ///< `--orbit`: yaw offset, pitch, distance, height.
    float devVale_ = -1.0f; ///< `--vale`: how much of the vale is left, whatever the game says.
    float devWalkTimer_ = 0.0f; ///< `walk` / `walkturn` items: seconds of scripted walking left.
    float devHug_ = 0.0f;       ///< `hug` / `orbit` items: the scripted walk leans into the nearest enemy, or circles it (radians off).
    bool devHugging_ = false;
    float devWalkTurn_ = 0.0f;  ///< Radians per second the scripted walk curves (walkturn).
    nu::Vec3 devWalkDir_{0.0f};
    bool devWalkLog_ = false; ///< `exitwalk`: log the position twice a second.
    ImGuiID uiHoveredId_ = 0;
    float uiHoverCooldown_ = 0.0f;
    bool uiBackPlayed_ = false;   ///< fire waits until LMB is released (the click that skipped)
    float screenFade_ = 0.0f;
    float hudShown_ = 1.0f; ///< The HUD fades out for a cutscene and back in after it.
    AppScreen lastScreen_ = AppScreen::MainMenu;
};

} // namespace nine
