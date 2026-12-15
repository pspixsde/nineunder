#pragma once

// Everything one run carries: reset on death (no going back, LORE / PLAYTEST #22), and the one
// struct a save file will hold (v0.16). Level, XP and Nox reset with it (PLAYTEST Q7).
// Moment-to-moment combat state (cooldowns, clip, timers) stays in PlayerCombat.

#include <string>
#include <vector>

namespace nine {

/// Skill tree nodes bought this run, by id (skill_tree.json; logic in skill_tree.hpp).
struct SkillTreeState {
    std::vector<std::string> owned;
};

struct RunState {
    int arena = 1;      ///< Arena I (Arena II arrives in v0.15).
    int wave = 0;       ///< 0-based; wave 0 is the enemies placed in the map.
    float hp = 0.0f;
    float maxHp = 0.0f;
    int level = 1;
    int xp = 0;         ///< Into the current level (progression.hpp).
    int nox = 0;
    int pureNox = 0;
    SkillTreeState skills{};
};

/// A fresh run at full health.
[[nodiscard]] inline RunState newRunState(float maxHp) {
    RunState run;
    run.hp = maxHp;
    run.maxHp = maxHp;
    return run;
}

} // namespace nine
