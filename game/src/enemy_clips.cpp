#include "enemy_clips.hpp"

#include "finisher.hpp"

#include <algorithm>

namespace nine {

namespace {
float phase(float left, float duration) {
    return std::clamp(1.0f - left / std::max(duration, 0.0001f), 0.0f, 1.0f);
}
} // namespace

EnemyClipPhase enemyClipPhase(const Enemy& e, const EnemyArchetype& a, float speed, bool retreat,
                              float deathDuration) {
    const bool hound = e.type == EnemyType::Hellhound;
    if (e.finisherTime >= 0.0f) {
        return {"finished", std::min(e.finisherTime / kFinisherSeconds, 1.0f)};
    }
    if (!e.alive) {
        return {"death", phase(deathDuration - e.deathTime, deathDuration)};
    }
    if (e.riseTimer > 0.0f) {
        return {"rise", phase(e.riseTimer, a.riseDuration)};
    }
    if (e.staggerTimer > 0.0f) {
        return {hound ? "hit" : "stagger", phase(e.staggerTimer, e.staggerDuration)};
    }
    if (e.windingUp) {
        return {hound ? "growl" : "spit_windup", phase(e.windupTimer, a.windupDuration)};
    }
    if (e.ai == EnemyAiState::Lunge) {
        return {"lunge", phase(e.lungeTimer, a.lungeDuration)};
    }
    if (e.ai == EnemyAiState::Recover) {
        return {"recover", phase(e.recoverTimer, a.lungeRecover)};
    }
    if (e.spitTimer > 0.0f) {
        return {"spit", phase(e.spitTimer, kSpitRecoil)};
    }
    if (speed < 0.08f) {
        return {"idle", 0.0f, 1.0f, true};
    }

    // Plant speeds measured by each rig_and_export.py (chr_*/clips.json).
    if (!hound && retreat) {
        return {"walk", 0.0f, -speed / 0.992f, true};
    }
    if (speed < (a.roamSpeed + a.chaseSpeed) * 0.5f) {
        return {hound ? "trot" : "walk", 0.0f, speed / (hound ? 2.110f : 0.992f), true};
    }
    return {hound ? "gallop" : "run", 0.0f, speed / (hound ? 5.804f : 5.815f), true};
}

float corpseSinkPhase(float elapsed, float fall, float hold, float sink) {
    if (elapsed < 0.0f) {
        return 1.0f;
    }
    const float start = fall + std::max(hold, 0.0f);
    if (elapsed < start) {
        return 0.0f;
    }
    return sink <= 0.0f ? 1.0f : std::min((elapsed - start) / sink, 1.0f);
}

bool anyEnemyAlive(std::span<const Enemy> enemies) {
    return std::any_of(enemies.begin(), enemies.end(), [](const Enemy& e) { return e.alive; });
}

} // namespace nine
