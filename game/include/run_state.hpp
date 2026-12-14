#pragma once

// Everything one run carries: reset on death (no going back, LORE / PLAYTEST #22), and the one
// struct a save file will hold (v0.16). Level / XP join in v0.12.
// Moment-to-moment combat state (cooldowns, clip, timers) stays in PlayerCombat.

namespace nine {

struct SkillTreeState {
    bool minorDashSteer = false;
    bool minorBarrierReload = false;
    bool majorDashSpeed = false;
    bool majorBarrierNova = false;
};

struct RunState {
    int arena = 1;      ///< Arena I (Arena II arrives in v0.15).
    int wave = 0;       ///< 0-based; wave 0 is the enemies placed in the map.
    float hp = 0.0f;
    float maxHp = 0.0f;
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
