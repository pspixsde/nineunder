#include "progression.hpp"

#include <algorithm>

namespace nine {

int xpToNextLevel(int level, const EconomyTuning& economy) {
    return std::max(1, economy.xpFirstLevel + economy.xpLevelStep * (std::max(1, level) - 1));
}

int totalXpForLevel(int level, const EconomyTuning& economy) {
    int total = 0;
    for (int l = 1; l < level; ++l) {
        total += xpToNextLevel(l, economy);
    }
    return total;
}

LevelReward levelReward(int level, const EconomyTuning& economy) {
    LevelReward reward;
    if (level < 2) {
        return reward;
    }
    reward.nox = economy.noxPerLevel;
    if (economy.pureNoxEveryLevels > 0 && level % economy.pureNoxEveryLevels == 0) {
        reward.pureNox = 1;
    }
    return reward;
}

ProgressionGain addXp(RunState& run, int xp, const EconomyTuning& economy) {
    ProgressionGain gain;
    run.xp += std::max(0, xp);
    for (int need = xpToNextLevel(run.level, economy); run.xp >= need; need = xpToNextLevel(run.level, economy)) {
        run.xp -= need;
        ++run.level;
        const LevelReward reward = levelReward(run.level, economy);
        run.nox += reward.nox;
        run.pureNox += reward.pureNox;
        ++gain.levels;
        gain.nox += reward.nox;
        gain.pureNox += reward.pureNox;
    }
    return gain;
}

} // namespace nine
