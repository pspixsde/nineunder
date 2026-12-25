#pragma once

#include "tuning.hpp"

#include <span>

namespace nine {

/// The placed enemies are wave one. Each later wave comes in groups.
struct WaveQueue {
    std::vector<EnemyType> order;
    int sent = 0;

    void start(WaveSpec wave);
    [[nodiscard]] int remaining() const { return static_cast<int>(order.size()) - sent; }
    /// Called only when no group is still on its way out.
    [[nodiscard]] int nextGroup(int alive, const EncounterTuning& tuning) const;
};

[[nodiscard]] const char* waveTitle(const WaveSpec& wave);

// Durations and contact cues in chr_warden/clips.json, in seconds.
inline constexpr float kWardenRoar = 3.75f;
inline constexpr float kRoarDrink = 0.85f; ///< Into it: his brother's fire starts to run into the lantern...
inline constexpr float kRoarBurst = 2.20f; ///< ...and he goes up in flames.
inline constexpr float kGuardRaise = 0.55f;
inline constexpr float kGuardLower = 0.50f;
inline constexpr float kRelease = 2.05f;
inline constexpr float kReleaseOut = 0.62f;  ///< The first flame leaves the lantern...
inline constexpr float kReleaseSpan = 0.80f; ///< ...and the last one, so much later.
inline constexpr int kFewestFlames = 2;      ///< With less in it he does not open the lantern.

struct AxeTiming {
    float swing;
    float contact;
    float until;   ///< It still cuts what comes into it.
    float recover;
    float travel;  ///< Metres the clip walks him forward at model scale 1...
    float from;    ///< ...between these moments.
    float to;
};

[[nodiscard]] AxeTiming axeTiming(AxeBlow blow);
/// 0..1 of the way his blow carries him, `t` seconds into the swing.
[[nodiscard]] float axeTravel(AxeBlow blow, float t);
[[nodiscard]] float windupSeconds(const Enemy& enemy, const EnemyArchetype& arch);
[[nodiscard]] float recoverSeconds(const Enemy& enemy, const EnemyArchetype& arch);
[[nodiscard]] bool axeInReach(const Enemy& enemy, const EnemyArchetype& arch, nu::Vec3 target);
/// Seconds from now until `blow` would land, if he started it.
[[nodiscard]] float secondsToLand(const Enemy& enemy, AxeBlow blow, const EnemyArchetype& arch);
/// Seconds until his blow lands; negative with none under way.
[[nodiscard]] float secondsToContact(const Enemy& enemy);
/// Two blows never land at once: may he start `blow` while his brother does what he does?
[[nodiscard]] bool mayStrike(const Enemy& enemy, AxeBlow blow, const Enemy& brother, const EnemyArchetype& arch);
/// The next spot for the twin that is not pressing `target`: round him on a ring, to the far side of `brother`.
[[nodiscard]] nu::Vec3 flankSpot(nu::Vec3 self, nu::Vec3 brother, nu::Vec3 target, float ring);
/// Does the raised lantern of the Warden at `feet` draw in a shot? `front`: he faces it.
[[nodiscard]] bool lanternDraws(nu::Vec3 shot, nu::Vec3 direction, nu::Vec3 glass, nu::Vec3 front, float reach);
/// Ends whatever he does with the lantern; what is in it stays.
void dropLantern(WardenState& warden);
void enrageSurvivor(Enemy& enemy);
[[nodiscard]] bool wardensDefeated(std::span<const Enemy> enemies);

} // namespace nine
