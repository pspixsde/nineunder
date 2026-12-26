#pragma once

// Gameplay numbers, loaded from assets/data/tuning.json (hot-reloaded in dev builds).
// The defaults below are the values tuning.json ships with (a test checks), so a missing file
// or key plays like the shipped game. The reasoning behind every number (the stat model of
// v0.11.0, PLAYTEST #24) is in BALANCE.md, whose *Current* column mirrors the file
// (scripts/sync_balance.ps1).

#include "enemy.hpp"
#include "run_state.hpp"

#include <array>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace nine {

struct FireballTuning {
    float damage = 34.0f;   ///< D, the stat model's unit of damage (BALANCE.md).
    float interval = 0.32f; ///< Seconds between shots.
    float speed = 36.0f;    ///< m/s (was 28 before PLAYTEST #8).
    float lifetime = 3.0f;
};

struct PlayerTuning {
    float maxHp = 620.0f;
    int clipSize = 6;
    float reloadDuration = 1.5f;
    float inkPoolSlow = 0.42f; ///< Move speed multiplier the moment he stands in ink.
    float inkSunkSlow = 0.3f; ///< ...and once it has drawn him all the way down. A dash tears him out.
    float inkSinkSeconds = 2.0f; ///< How long that takes; quicker standing still, slower while he wades.
    float landSlow = 0.55f; ///< Move speed lost the moment he lands from about 3 m; less from lower ledges.
    float landSlowSeconds = 0.3f; ///< Until he has all of it back.
    FireballTuning fireball{};
};

struct LavaWaveTuning { ///< Q: a wave of molten rock rolling forward (PLAYTEST #16a).
    float damage = 68.0f;    ///< 2 D.
    float cooldown = 7.0f;
    float range = 9.0f;      ///< Metres it rolls (less if a wall or the shore stops it).
    float speed = 15.0f;     ///< m/s of the front.
    float startWidth = 2.4f; ///< Metres across where it starts...
    float endWidth = 5.0f;   ///< ...and at full range.
    float knockback = 2.8f;  ///< Metres an enemy is carried along the wave.
    float stagger = 0.8f;    ///< Seconds a hit enemy can't attack (a wind-up or lunge is broken).
    float windup = 0.28f;    ///< Seconds from the key to the wave: he rears up and drives his claws into the ground.
    float brace = 0.55f;     ///< Seconds he stands rooted for it (a dash breaks free).
};

struct DashTuning { ///< Shift: a long, fast slide he can see and steer (PLAYTEST #13), not a blink.
    float cooldown = 5.0f;
    float speed = 26.0f;    ///< m/s at full burst (he runs 7).
    float duration = 0.42f; ///< Seconds; eases out over the last 30 %.
    float turnRate = 150.0f; ///< Degrees per second he can steer while dashing.
    float speedBuffDuration = 2.0f; ///< Major skill "dash momentum".
    float speedBuffMul = 1.5f;
};

struct ScorchTuning { ///< Trail left by the dash.
    float duration = 3.0f;
    float radius = 1.1f;
    float dps = 12.0f;
    float tickInterval = 0.5f;
    float enemySlow = 0.5f; ///< Enemy move speed multiplier inside a zone.
};

struct BarrierTuning { ///< E
    float cooldown = 16.0f;
    float duration = 4.0f;
    float absorbFraction = 0.5f; ///< Of the player's max HP.
    float novaDamage = 68.0f;    ///< Major skill "barrier nova" (2 D).
    float novaRadius = 4.6f;
    float novaKnockback = 4.0f;
};

struct UltimateTuning { ///< Space
    float cooldown = 45.0f;
    float duration = 10.0f;      ///< From the eruption on.
    float windup = 0.5f;         ///< From the key to the eruption (ULT_ERUPT in clips.py).
    float brace = 1.15f;         ///< Rooted, holding his fire and beyond harm this long; a dash breaks free.
    float fireInterval = 0.12f;
    float reloadDuration = 0.65f;
    float fireballDamage = 46.0f; ///< 1.35 D, plus a burn stack.
};

struct BurnTuning { ///< Stacks applied by ult fireballs and ult melee.
    float duration = 2.0f;
    float dps = 12.0f;
    float tickInterval = 0.5f;
};

struct AbilityTuning {
    LavaWaveTuning lavaWave{};
    DashTuning dash{};
    ScorchTuning scorch{};
    BarrierTuning barrier{};
    UltimateTuning ultimate{};
    BurnTuning burn{};
};

// Major skills (PLAYTEST #17; skill_tree.hpp). Damage is in fireballs (D), so it follows the
// fireball's damage and its minors.
struct PyroclasmTuning { ///< The last shot of a clip is heavy and bursts.
    float damageMul = 2.0f;   ///< Of a fireball, on the enemy it hits.
    float blastMul = 1.0f;    ///< Of a fireball, to everything else in the blast.
    float blastRadius = 2.5f; ///< Metres.
};

struct MoltenWakeTuning { ///< The lava wave's path stays molten.
    float duration = 3.0f; ///< Seconds the molten patches burn (scorch DPS and slow).
};

struct TwinFlowTuning { ///< The lava wave holds charges.
    int charges = 2;
};

struct CinderRushTuning { ///< The dash hits what it passes through.
    float damageMul = 2.0f; ///< Of a fireball, once per enemy per dash.
    float stagger = 0.8f;   ///< Seconds; breaks a wind-up or a lunge.
    float reach = 0.6f;     ///< Metres beyond his and the enemy's bodies.
    float refund = 0.5f;    ///< Seconds off the dash's cooldown per enemy.
};

struct ReturningFireTuning { ///< Spit the barrier absorbs flies back; biters burn.
    float damageMul = 2.0f; ///< Of a fireball, the returned shot.
    float refund = 0.5f;    ///< Seconds off the barrier's cooldown per blow it takes.
    float stagger = 0.8f;   ///< Seconds whatever struck the barrier can't attack.
};

struct SkillTuning {
    PyroclasmTuning pyroclasm{};
    MoltenWakeTuning moltenWake{};
    TwinFlowTuning twinFlow{};
    CinderRushTuning cinderRush{};
    ReturningFireTuning returningFire{};
};

/// A number for each rank of a vestige: tuning.json `<key>.faded`, `.restless`, `.unbroken`.
struct Ranked {
    std::array<float, kVestigeRanks> at{};

    /// 0 for rank 0: he does not carry it.
    [[nodiscard]] float operator()(int rank) const { return rank < 1 ? 0.0f : at[static_cast<size_t>(rank < kVestigeRanks ? rank - 1 : kVestigeRanks - 1)]; }
};

// Vestiges (vestiges.hpp). Damage is in fireballs (D), as for the major skills.
struct StoppedCountTuning { ///< Everyone but him stands still.
    float cooldown = 32.0f;
    Ranked seconds{{2.4f, 3.0f, 3.8f}};
    Ranked interest{{0.1f, 0.2f, 0.4f}}; ///< On top of the damage they took meanwhile.
    float wardenShare = 0.5f;            ///< So much of the time holds a Warden.
};
struct UndertowTuning { ///< A whirl of ink that drags them together.
    float cooldown = 18.0f;
    float range = 14.0f;    ///< Metres he can throw it.
    float seconds = 1.5f;   ///< Until it shuts.
    float pull = 7.5f;      ///< m/s on an Imp; heavier ones less (enemies.<id>.knockback).
    float burst = 3.2f;     ///< Metres round its middle that it hurts as it shuts.
    Ranked radius{{6.0f, 7.0f, 8.5f}};
    Ranked damageMul{{1.2f, 1.8f, 2.6f}};
};
struct EmptyHuskTuning { ///< He leaves a husk behind.
    float cooldown = 24.0f;
    float notice = 24.0f;   ///< Metres from which they fall for it.
    float blastRadius = 4.0f;
    Ranked seconds{{4.0f, 5.0f, 6.0f}};
    Ranked damageMul{{1.2f, 1.8f, 2.6f}}; ///< When it goes to pieces.
};
struct SunkPanTuning { ///< What he has just lost, weighed back.
    float cooldown = 20.0f;
    float window = 5.0f;    ///< Seconds back that count.
    float radius = 7.0f;
    Ranked healShare{{0.35f, 0.45f, 0.6f}};
    Ranked damageShare{{0.6f, 0.9f, 1.3f}};
};
struct TollLinkTuning {
    float reach = 7.0f;
    Ranked share{{0.25f, 0.35f, 0.5f}}; ///< Of a shot, to the nearest other enemy.
};
struct EndlessHuntTuning {
    int stacks = 5;
    float seconds = 5.0f;   ///< Since the last kill, until all of it is gone.
    Ranked speed{{0.04f, 0.055f, 0.075f}}; ///< Per stack: his legs, his fire and his reload.
};
struct HeldBreathTuning {
    float radius = 3.2f;
    Ranked damageMul{{0.8f, 1.2f, 1.8f}};
};
struct FifthStrokeTuning {
    int strokes = 5;
    Ranked damageMul{{1.8f, 2.4f, 3.2f}};
};
struct RiversCrustTuning {
    Ranked seconds{{10.0f, 8.0f, 6.0f}}; ///< Unhurt, until it has grown.
    Ranked share{{0.5f, 0.65f, 0.8f}};   ///< Of a blow that it takes.
};
struct UnfinishedSentenceTuning {
    float spared = 1.2f;    ///< Seconds after it that nothing hurts him.
    float radius = 5.0f;    ///< Whoever stands this near is thrown back.
    Ranked hp{{0.2f, 0.3f, 0.45f}}; ///< Of his max HP, that he is left with.
};
struct SinnersThirstTuning {
    float seconds = 5.0f;   ///< After he has left the ink.
    Ranked damage{{0.15f, 0.25f, 0.4f}};
};
struct CollectorsGripTuning {
    Ranked refund{{0.4f, 0.7f, 1.1f}}; ///< Seconds off every cooldown, for each thing he breaks.
};

struct VestigeTuning {
    int passiveSlots = 4;    ///< 1 .. kMaxPassiveVestiges.
    int fuseRestless = 2;    ///< Nox, to raise one to that rank.
    int fuseUnbroken = 4;
    int burnFaded = 1;       ///< Nox he gets for one he burns.
    int burnRestless = 2;
    int burnUnbroken = 4;
    float burnSeconds = 0.7f; ///< He holds the key so long.
    float reach = 2.3f;      ///< Metres from which he can take one.
    int weighings = 3;       ///< At the great scales, once every chain is broken; one less for each that holds.
    float chanceRestless = 0.18f;
    float chanceUnbroken = 0.03f;
    float twinWeight = 3.0f; ///< How much likelier one he already carries comes up.
    float bruteChance = 1.0f; ///< That one falls out when he dies.
    float bruteLuck = 0.12f;
    float coffinChance = 0.16f;
    float houndChance = 0.05f;
    float impChance = 0.02f;
    StoppedCountTuning stoppedCount{};
    UndertowTuning undertow{};
    EmptyHuskTuning emptyHusk{};
    SunkPanTuning sunkPan{};
    TollLinkTuning tollLink{};
    EndlessHuntTuning endlessHunt{};
    HeldBreathTuning heldBreath{};
    FifthStrokeTuning fifthStroke{};
    RiversCrustTuning riversCrust{};
    UnfinishedSentenceTuning unfinishedSentence{};
    SinnersThirstTuning sinnersThirst{};
    CollectorsGripTuning collectorsGrip{};
};

/// Killing a badly hurt Imp or Hellhound by hand (finisher.hpp): the only way to get HP back in a fight.
struct FinisherTuning {
    float healthFraction = 0.3f; ///< At or below this share of its HP it can be finished (an Imp: 3 fireballs in).
    float reach = 3.6f;          ///< Metres between the two of them, at most.
    float healFraction = 0.15f;  ///< An Imp's, of his max HP: two spits' worth.
    float houndHealFraction = 0.025f; ///< A Hellhound's: next to nothing, it has no soul to burn.
    float healSeconds = 0.6f;    ///< It streams into him over this long, from the killing blow on.
};

/// Body against body (body_contact.hpp).
struct BodyTuning {
    float heavyKnockback = 0.5f; ///< Enemies that take no more than this share of a knockback stand like stone.
    float touch = 0.3f;          ///< Metres round a heavy body in which he brushes against it.
    float heavySlow = 0.5f;      ///< His speed along a heavy body.
    float lightSlow = 0.72f;     ///< His speed through light ones, however many there are.
    float shoveSpeed = 9.0f;     ///< He shoulders light ones aside this fast; in a dash as fast as he comes.
    float easeSpeed = 6.0f;      ///< A heavy body eases him out of itself no faster than this.
    float yieldSpeed = 2.5f;     ///< A heavy body steps back from him no faster than this.
};

struct EncounterTuning {
    float waveBreather = 2.2f;  ///< Quiet beat after a wave dies.
    float riseTelegraph = 1.9f; ///< Husks shake and eyes burn in the crevices before the first one comes out.
    float riseStagger = 0.8f;   ///< Between enemies of one group.
    int waveCapacity = 5;       ///< Alive or on their way out at once.
    int reinforceAt = 2;        ///< Send the next group at this many survivors.
    float gateOpenSeconds = 3.0f;
};

/// Props his attacks break (breakables.hpp): fireballs that land before each one goes, and how many
/// of them his other attacks are worth.
struct BreakableTuning {
    int urnHits = 2;
    int bonesHits = 1;
    int huskHits = 2;
    int tallyHits = 3;
    int brazierHits = 4;
    int cageHits = 5;
    int coffinHits = 3;
    int anchorHits = 6; ///< What a toll chain is anchored in.
    int waveHits = 3;  ///< The lava wave.
    int blastHits = 2; ///< Pyroclasm's burst, on top of the shot itself.
    int novaHits = 2;  ///< The barrier's nova.
    float shardSeconds = 7.0f; ///< The pieces lie around this long, then sink.
    int urnXp = 1; ///< What breaking one gives him (BALANCE.md -> Progression, rule 5).
    int bonesXp = 1;
    int huskXp = 1; ///< An empty one: what sits in a full one pays for itself.
    int tallyXp = 1;
    int brazierXp = 1;
    int cageXp = 2;
    int coffinXp = 2;
};

/// XP, levels and Nox (PLAYTEST #18; BALANCE.md -> Progression). Kills give XP (enemies.<id>.xp),
/// levels give Nox.
struct EconomyTuning {
    int xpFirstLevel = 40;      ///< XP from level 1 to 2 (Arena I's wave 1).
    int xpLevelStep = 10;       ///< Each further level needs this much more.
    int noxPerLevel = 2;
    int pureNoxEveryLevels = 3; ///< A Pure Nox at levels 3, 6, 9 ...
};

struct FeelTuning {
    float hitstopLight = 0.035f; ///< Fireball hit.
    float hitstopHeavy = 0.055f; ///< Melee / ult hit.
    float cameraKickLight = 0.55f; ///< Degrees of pitch.
    float cameraKickHeavy = 1.1f;
    float hitGap = 0.3f;    ///< Hits closer together than this soften, and stop the world only once.
    float hitFlash = 0.18f; ///< Enemy hit flash, seconds.
    float corpseHold = 1.0f; ///< Seconds on the ground after the fall.
    float corpseSink = 0.8f; ///< Seconds to sink out of sight.
    float footfallKick = 0.35f; ///< Degrees the camera dips on each of his steps (v0.13: was 0.18).
    int footfallAsh = 9;        ///< Ash motes kicked up by each step (v0.13: was 5).
    float shakeDegrees = 1.8f;  ///< Camera shake at full strength; it never moves the aim.
    float shakeFade = 1.5f;     ///< Strength lost per second.
    float shakeSlam = 0.5f;     ///< Strength (0..1) when his claws or fists hit the ground.
    float shakeWave = 1.0f;     ///< Strength when the lava wave breaks out.
    float hitstopFinisher = 0.09f; ///< The finisher's killing blow.
    float shakeFinisher = 0.75f;   ///< Strength when the victim hits the ground.
};

struct Tuning {
    PlayerTuning player{};
    AbilityTuning abilities{};
    SkillTuning skills{};
    VestigeTuning vestiges{};
    FinisherTuning finisher{};
    EnemyArchetypes enemies = defaultEnemyArchetypes();
    BodyTuning bodies{};
    EncounterTuning encounter{};
    BreakableTuning breakables{};
    EconomyTuning economy{};
    FeelTuning feel{};
};

/// One tunable number and its key in tuning.json ("player.fireball.speed").
struct TuningField {
    std::string key;
    float* f = nullptr;
    int* i = nullptr;
};

/// Every tunable number in `tuning`, in file order. Pointers refer into `tuning`.
[[nodiscard]] std::vector<TuningField> tuningFields(Tuning& tuning);

/// Parses tuning.json text into `tuning`. Keys that are missing keep the value `tuning` already
/// has. Unknown keys and values of the wrong type are reported in `warnings` and skipped. If the
/// text is not valid JSON, `tuning` is left untouched, the error is in `error`, and it returns false.
bool parseTuning(std::string_view text, Tuning& tuning, std::vector<std::string>& warnings, std::string& error);

/// Reads the file and calls parseTuning.
bool loadTuning(const std::filesystem::path& path, Tuning& tuning, std::vector<std::string>& warnings,
                std::string& error);

/// tuning.json text for `tuning` (two-space indent, keys in file order).
[[nodiscard]] std::string formatTuning(const Tuning& tuning);

} // namespace nine
