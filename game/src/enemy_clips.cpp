#include "enemy_clips.hpp"

#include "den_chains.hpp"
#include "finisher.hpp"
#include "encounter.hpp"
#include "snare.hpp"

#include <algorithm>
#include <cmath>

namespace nine {

namespace {
// chr_hellhound/flayed/clips.json: what each clip covers at its own speed.
constexpr float kHoundTrot = 2.6f;     // m/s
constexpr float kHoundGallop = 6.4f;   // m/s
constexpr float kHoundTurn = 1.74533f; // rad/s
// chr_brute/clips.json
constexpr float kBruteWalk = 1.3f;
constexpr float kBruteStride = 3.6f;
constexpr float kBruteTurn = 1.74533f;
constexpr float kBruteShielded = 2.6f;

float phase(float left, float duration) {
    return std::clamp(1.0f - left / std::max(duration, 0.0001f), 0.0f, 1.0f);
}
} // namespace

namespace {

EnemyClipPhase swarmerClip(const SwarmerState& s, float struck, float strike) {
    switch (s.move) {
    case SwarmMove::Emerge: return {"emerge", std::min(s.time / kSwarmEmerge, 1.0f)};
    case SwarmMove::Enter: return {"emerge", 1.0f - std::min(s.time / kSwarmEmerge, 1.0f)};
    case SwarmMove::Crawl: return s.time < s.crawl ? EnemyClipPhase{"crawl", 0.0f, 1.0f, true} : EnemyClipPhase{"idle", 0.0f, 1.0f, true};
    case SwarmMove::Fall: return {"death", std::min(s.time / kSwarmDrop, 1.0f)};
    case SwarmMove::Lie:
    case SwarmMove::Gone: return {"land", std::min(s.time / kSwarmLand, 1.0f)};
    default: break;
    }
    if (struck > 0.0f) {
        return {"hit", phase(struck, strike)};
    }
    switch (s.move) {
    case SwarmMove::Rear: return {"rear", s.time};
    case SwarmMove::Dive: return {"dive", 0.0f, 1.0f, true};
    case SwarmMove::Bite: return {"bite", std::min(s.time / kSwarmBite, 1.0f)};
    default: return {s.darting ? "dash" : "fly", 0.0f, 1.0f, true};
    }
}

EnemyClipPhase nestClip(const Enemy& e) {
    if (!e.alive) {
        return {"death", std::min(e.nest.dead / kNestDeath, 1.0f)};
    }
    if (e.nest.mood == NestMood::Waking) {
        return {"wake", std::min(e.nest.time / kNestWake, 1.0f)};
    }
    if (e.nest.shudder >= 0.0f) {
        return {"hit", std::min(e.nest.shudder / kNestShudder, 1.0f)};
    }
    return {e.nest.mood == NestMood::Awake ? "awake" : "idle", 0.0f, 1.0f, true};
}

} // namespace

EnemyClipPhase enemyClipPhase(const Enemy& e, const EnemyArchetype& a, float speed, bool retreat,
                              float deathDuration, float sideSpeed) {
    if (e.type == EnemyType::Swarmer) {
        EnemyClipPhase clip = swarmerClip(e.swarm, e.staggerTimer, e.staggerDuration);
        if (clip.name == "rear") {
            clip.phase = std::min(clip.phase / std::max(a.windupDuration, 0.001f), 1.0f);
        }
        return clip;
    }
    if (e.type == EnemyType::Nest) {
        return nestClip(e);
    }
    const bool hound = e.type == EnemyType::Hellhound;
    const bool brute = e.type == EnemyType::Brute;
    if (e.finisherTime >= 0.0f) {
        return {"finished", std::min(e.finisherTime / finisherMove(e.type).seconds, 1.0f)};
    }
    if (e.type == EnemyType::Sludge) {
        return sludgeClip(e, a, deathDuration);
    }
    if (!e.alive) {
        return {"death", phase(deathDuration - e.deathTime, deathDuration)};
    }
    if (e.type == EnemyType::Warden) {
        const auto& w = e.warden;
        const AxeTiming timing = axeTiming(w.blow);
        const bool kick = w.blow == AxeBlow::Kick;
        const bool chop = w.blow == AxeBlow::Chop;
        const bool sweep = w.blow == AxeBlow::Sweep;
        if (w.emergeTime >= 0.0f) {
            return {"emerge", std::min(w.emergeTime / kEmergeSeconds, 1.0f)};
        }
        if (w.roarLeft > 0.0f) {
            return {"roar", phase(w.roarLeft, kWardenRoar)};
        }
        if (e.staggerTimer > 0.0f) {
            return {"stagger", phase(e.staggerTimer, e.staggerDuration)};
        }
        if (e.windingUp) {
            return {chop ? "chop_windup" : "sweep_windup", phase(e.windupTimer, windupSeconds(e, a))};
        }
        if (e.ai == EnemyAiState::Lunge) {
            return {kick ? "kick" : chop ? "chop" : sweep ? "sweep" : "backhand", phase(e.lungeTimer, timing.swing)};
        }
        if (e.ai == EnemyAiState::Recover) {
            return {kick ? "kick_recover" : chop ? "chop_recover" : sweep ? "sweep_recover" : "backhand_recover",
                    phase(e.recoverTimer, recoverSeconds(e, a))};
        }
        if (w.snareTime >= 0.0f) {
            return {"snare", std::min(w.snareTime / kSnareSeconds, 1.0f)};
        }
        switch (w.lantern) {
        case LanternMove::Raise: return {"guard_raise", std::min(w.lanternTime / kGuardRaise, 1.0f)};
        case LanternMove::Lower: return {"guard_lower", std::min(w.lanternTime / kGuardLower, 1.0f)};
        case LanternMove::Release: return {"release", std::min(w.lanternTime / kRelease, 1.0f)};
        case LanternMove::Guard:
            return speed < 0.3f ? EnemyClipPhase{"guard", 0.0f, 1.0f, true}
                                : EnemyClipPhase{"guard_walk", 0.0f, speed / (enemyModelScale(a) * 1.05f), true};
        case LanternMove::Down: break;
        }
        if (speed < 0.45f && std::abs(e.yawRate) > 0.35f) {
            return {"turn", 0.0f, e.yawRate / glm::radians(w.mirrored ? -60.0f : 60.0f), true};
        }
        if (speed < 0.15f) {
            return {"idle", 0.0f, 1.0f, true};
        }
        const bool walk = speed < 2.5f;
        return {walk ? "walk" : "run", 0.0f, speed / (enemyModelScale(a) * (walk ? 1.25f : 4.8f)), true};
    }
    if (e.riseTimer > 0.0f && e.type == EnemyType::Imp) {
        return {"hatch", phase(e.riseTimer, a.riseDuration)};
    }
    if (e.leap.active()) {
        return {"leap", std::min(e.leap.time / kLeapSeconds, 1.0f)};
    }
    if (e.staggerTimer > 0.0f) {
        return {hound ? "hit" : "stagger", phase(e.staggerTimer, e.staggerDuration)};
    }
    if (e.leap.land > 0.0f) {
        return {"land", phase(e.leap.land, leapTiming(e.type).land)};
    }
    if (e.windingUp) {
        return {hound ? "growl" : brute ? "slam_windup" : "spit_windup", phase(e.windupTimer, a.windupDuration)};
    }
    if (e.ai == EnemyAiState::Lunge) {
        return {brute ? "slam" : "lunge", phase(e.lungeTimer, a.lungeDuration)};
    }
    if (e.ai == EnemyAiState::Recover) {
        return {"recover", phase(e.recoverTimer, a.lungeRecover)};
    }
    if (e.scavenging.time >= 0.0f) {
        return {"scavenge", std::min(e.scavenging.time / kScavengeSeconds, 1.0f)};
    }
    switch (e.shield.move) {
    case ShieldMove::Raise: return {"shield_raise", std::min(e.shield.time / kShieldRaise, 1.0f)};
    case ShieldMove::Lower: return {"shield_lower", std::min(e.shield.time / kShieldLower, 1.0f)};
    case ShieldMove::Up:
        return speed < 0.3f ? EnemyClipPhase{"shield", 0.0f, 1.0f, true}
                            : EnemyClipPhase{"shield_walk", 0.0f, speed / (enemyModelScale(a) * kBruteShielded), true};
    case ShieldMove::Down: break;
    }
    // Keep the release key intact for the lip socket. After it, moving Imps
    // use a gait below the waist and layer the remaining recoil over it.
    if (e.spitTimer >= kSpitRecoil || (e.spitTimer > 0.0f && speed < 0.08f)) {
        return {"spit", phase(e.spitTimer, kSpitRecoil)};
    }
    if ((hound || brute) && speed < 0.45f && std::abs(e.yawRate) > 0.35f) {
        return {"turn", 0.0f, e.yawRate / (hound ? kHoundTurn : kBruteTurn), true}; // round on the spot; backwards to its right
    }
    if (speed < (hound ? 0.30f : brute ? 0.15f : 0.08f)) {
        return {"idle", 0.0f, 1.0f, true};
    }

    // The speed at which each gait's feet hold the ground (chr_*/clips.json).
    if (brute) {
        const bool walk = speed < (a.roamSpeed + a.chaseSpeed) * 0.5f;
        return {walk ? "walk" : "stride", 0.0f, speed / (enemyModelScale(a) * (walk ? kBruteWalk : kBruteStride)), true};
    }
    if (e.type == EnemyType::Imp && std::abs(sideSpeed) > 0.7071f * speed) {
        return {"sidestep", 0.0f, std::copysign(speed / 1.15f, sideSpeed), true};
    }
    if (!hound && retreat) {
        return {"back", 0.0f, speed / 2.1f, true};
    }
    if (speed < (a.roamSpeed + a.chaseSpeed) * 0.5f) {
        return {hound ? "trot" : "walk", 0.0f, speed / (hound ? kHoundTrot : 1.7f), true};
    }
    return {hound ? "gallop" : "run", 0.0f, speed / (hound ? kHoundGallop : 4.6f), true};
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
