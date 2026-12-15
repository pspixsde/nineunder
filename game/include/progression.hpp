#pragma once

// XP, levels and the Nox they pay out (PLAYTEST #18). Kills give XP; each level gives Nox, and
// every few levels a Pure Nox. The numbers are in tuning.json -> economy, the curve and the
// reasoning in BALANCE.md -> Progression.

#include "run_state.hpp"
#include "tuning.hpp"

namespace nine {

/// XP needed to go from `level` to `level + 1` (40, 50, 60 ... with the shipped numbers).
[[nodiscard]] int xpToNextLevel(int level, const EconomyTuning& economy);

/// XP from the start of a run (level 1, no XP) to reach `level`.
[[nodiscard]] int totalXpForLevel(int level, const EconomyTuning& economy);

/// What reaching `level` pays into the wallet.
struct LevelReward {
    int nox = 0;
    int pureNox = 0;
};
[[nodiscard]] LevelReward levelReward(int level, const EconomyTuning& economy);

/// What one addXp call gave.
struct ProgressionGain {
    int levels = 0; ///< Levels gained (one grant can cross several).
    int nox = 0;
    int pureNox = 0;
};

/// Adds `xp` to the run and levels up as often as it fills, paying each level's reward.
ProgressionGain addXp(RunState& run, int xp, const EconomyTuning& economy);

} // namespace nine
