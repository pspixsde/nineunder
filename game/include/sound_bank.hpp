#pragma once

#include "nu/audio/audio_engine.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <random>
#include <string>
#include <vector>

namespace nine {

/// One-shot sound events. File names live in sound_bank.cpp (and docs/AUDIO.md).
enum class Sfx : std::uint8_t {
    FireballCast,
    FireballHit,
    SlashSwing,
    SlashHit,
    LavaWave, ///< Q: the ground cracks and molten rock surges forward
    Dash,
    BarrierUp,
    BarrierHit,
    BarrierBreak,
    BarrierNova,
    UltStart,
    Reload,
    ReloadFast,
    ReloadImpact,
    ReloadClash, ///< on the run: his fists break on each other
    ReloadDone,
    EmptyClick,
    Step,
    StepInk,
    PlayerHurt,
    PlayerDeath,
    FinisherGrab, ///< his hand closes on an Imp's throat
    FinisherBlow, ///< his claw goes through it
    FinisherSlam, ///< it hits the ground
    FinisherHeal, ///< its fire runs into him
    ImpWindup,
    ImpSpit,
    ImpDeath,
    HellhoundGrowl, ///< Hellhound wind-up
    HellhoundLunge, ///< Hellhound leaps and snaps
    HellhoundDeath,
    BruteWindup, ///< Scavenger Brute: the coffin goes up
    BruteSwing,  ///< ...comes down
    BruteSlam,   ///< ...and lands
    BruteDeath,
    NestWake,     ///< a nest clenches and its holes tear open
    NestHit,      ///< a blow goes through it
    NestBurst,    ///< it bursts along the groove
    SwarmerEmerge, ///< one squeezes out of a hole
    SwarmerRear,  ///< it hangs back, jaws clicking: the warning
    SwarmerDart,  ///< it throws itself forward
    SwarmerBite,
    SwarmerDeath,
    SwarmerLand,  ///< it hits the ground, dead
    SnareDraw,   ///< a Warden pulls the chain snare off his hip
    SnareWhirl,  ///< ...once for every turn over his head
    SnareCatch,  ///< it wraps round Scoriath
    SnareStrain, ///< he throws himself against it
    SnareBreak,  ///< ...and bursts it
    SnareFall,   ///< it misses him and hits stone, or breaks on his barrier
    SludgeWindup, ///< Walking Sludge: it draws its tentacle back
    SludgeStrike, ///< ...and shoots it out, or beats with it
    SludgeHit,    ///< the club lands, on him or on what is behind him
    SludgeLetGo,  ///< its pads tear off the ceiling
    SludgeSlam,   ///< ...and it hits the ground
    SludgeDrip,   ///< bile, dripping off what hangs up there
    SludgeDeath,
    HuskHatch, ///< an Imp comes out of its husk
    WaveStir,  ///< the next wave stirs
    GateOpen,
    ImpactStone, ///< a shot hits stone (columns, walls, terrain, ground)
    ImpactWood,  ///< a shot hits wood (the gate)
    ImpactIron,  ///< a shot hits iron (cages, braziers)
    ImpactBone,  ///< a shot hits a bone pile
    InkSplat,    ///< Imp spit or a shot lands in ink
    InkQuench,   ///< the molten rock of a fireball goes out in it
    InkPull,     ///< a leg torn out of it
    LandHeavy,   ///< Scoriath comes down off a ledge
    ImpactClay,  ///< a shot hits an urn
    BreakClay,   ///< props going to pieces (breakables.hpp)
    BreakStone,
    BreakIron,
    BreakBone,
    UiHover,   ///< pointer moves onto a menu widget
    UiConfirm, ///< any menu / editor / skill-tree widget click
    UiBack,    ///< leaving a menu (BACK, Esc)
    SkillUnlock,
    LevelUp, ///< XP filled a level (PLAYTEST #18)
    Count
};

/// Looping beds.
enum class Loop : std::uint8_t {
    ArenaAmbience,
    Brazier,
    InkPool,
    InkFall,
    Vale,     ///< Sun-Glint Vale: wind in the grass, birds (the cutscenes at the gate)
    ValeFade, ///< it goes; a loop only so that a skipped scene can stop it
    UltBurn,
    Swarm, ///< wings: one bed for all that fly
    MenuMusic,
    ArenaMusic,
    Count
};

/// Maps game events to files under audio/, with variants (`name.ogg`, `name_01.ogg`, …),
/// random pitch, no immediate repeat of a variant, and placeholder fallbacks.
class SoundBank {
public:
    /// (Re)scan `audioRoot` (the folder holding sfx/, amb/, music/). Cheap; call again to pick
    /// up newly dropped files.
    void scan(nu::AudioEngine& audio, const std::filesystem::path& audioRoot);

    void play(Sfx sfx, float volumeScale = 1.0f);
    void playAt(Sfx sfx, const nu::Vec3& position, float volumeScale = 1.0f);
    /// Starts a loop; 0 if the loop has no file. `position` makes it spatial.
    nu::SoundHandle startLoop(Loop loop, float fadeInSeconds, const nu::Vec3* position = nullptr);

    /// `scale` of the loop's own volume.
    void setLoopVolume(Loop loop, nu::SoundHandle handle, float scale);

    [[nodiscard]] bool has(Sfx sfx) const;
    [[nodiscard]] bool has(Loop loop) const;
    /// e.g. "12/25 sound events, 1/6 loops have their own files".
    [[nodiscard]] std::string summary() const;

private:
    void playImpl(Sfx sfx, bool spatial, const nu::Vec3& position, float volumeScale);

    nu::AudioEngine* audio_ = nullptr;
    std::array<std::vector<std::filesystem::path>, static_cast<size_t>(Sfx::Count)> sfxFiles_{};
    std::array<bool, static_cast<size_t>(Sfx::Count)> sfxIsFallback_{};
    std::array<int, static_cast<size_t>(Sfx::Count)> lastVariant_{};
    std::array<std::vector<std::filesystem::path>, static_cast<size_t>(Loop::Count)> loopFiles_{};
    std::mt19937 rng_{std::random_device{}()};
};

} // namespace nine
