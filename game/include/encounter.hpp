#pragma once

#include "tuning.hpp"

#include <span>

namespace nine {

/// The placed enemies are wave one. Each later wave has a queue of groups from the ink.
struct WaveQueue {
    std::vector<EnemyType> order;
    int sent = 0;

    void start(WaveSpec wave);
    [[nodiscard]] int remaining() const { return static_cast<int>(order.size()) - sent; }
    /// Called only when no group is still rising.
    [[nodiscard]] int nextGroup(int alive, const EncounterTuning& tuning) const;
};

// Durations and contact cues in chr_warden/clips.json, in seconds.
inline constexpr float kWardenRoar = 3.1f;
struct AxeTiming {
    float swing;
    float contact;
    float recover;
};

[[nodiscard]] AxeTiming axeTiming(AxeBlow blow);
[[nodiscard]] float windupSeconds(const Enemy& enemy, const EnemyArchetype& arch);
[[nodiscard]] bool axeInReach(const Enemy& enemy, const EnemyArchetype& arch, nu::Vec3 target);
void enrageSurvivor(Enemy& enemy);
[[nodiscard]] bool wardensDefeated(std::span<const Enemy> enemies);

} // namespace nine
