#include "encounter.hpp"
#include "snare.hpp"

#include <algorithm>
#include <cmath>

namespace nine {

void WaveQueue::start(WaveSpec wave) {
    sent = 0;
    order.clear();
    // Alternate ranged and melee pressure. Space the Brutes across the wave so the
    // first one arrives with support and the last one has to be fought in the open.
    for (int i = 0; i < std::max(wave.imps, wave.hellhounds); ++i) {
        if (i < wave.imps) {
            order.push_back(EnemyType::Imp);
        }
        if (i < wave.hellhounds) {
            order.push_back(EnemyType::Hellhound);
        }
    }
    for (int i = 1; i <= wave.brutes; ++i) {
        const int slot = i * wave.total() / (wave.brutes + 1);
        order.insert(order.begin() + slot, EnemyType::Brute);
    }
}

int WaveQueue::nextGroup(int alive, const EncounterTuning& tuning) const {
    const int capacity = std::max(1, tuning.waveCapacity);
    if (alive > std::clamp(tuning.reinforceAt, 0, capacity - 1)) {
        return 0;
    }
    return std::min(capacity - alive, remaining());
}

const char* waveTitle(const WaveSpec& wave) {
    return wave.brutes > 1 ? "SCAVENGER BRUTES" : wave.brutes == 1 ? "SCAVENGER BRUTE"
           : wave.hellhounds > wave.imps ? "HELLHOUND PACK" : "THE HUSKS CRACK";
}

AxeTiming axeTiming(AxeBlow blow) {
    switch (blow) {
    case AxeBlow::Sweep: return {0.45f, 0.083f, 0.167f, 1.05f, 3.2f, 0.0f, 0.12f};
    case AxeBlow::Backhand: return {0.683f, 0.333f, 0.417f, 1.217f, 1.7f, 0.25f, 0.37f};
    case AxeBlow::Kick: return {0.483f, 0.20f, 0.20f, 0.75f, 0.0f, 0.0f, 0.2f};
    default: return {0.45f, 0.10f, 0.10f, 1.60f, 0.9f, 0.0f, 0.10f};
    }
}

float axeTravel(AxeBlow blow, float t) {
    const AxeTiming timing = axeTiming(blow);
    return glm::smoothstep(timing.from, timing.to, t);
}

float windupSeconds(const Enemy& enemy, const EnemyArchetype& arch) {
    if (enemy.type != EnemyType::Warden) {
        return arch.windupDuration;
    }
    if (enemy.warden.blow == AxeBlow::Kick) {
        return 0.0f;
    }
    return (enemy.warden.blow == AxeBlow::Sweep ? arch.sweepWindup : arch.windupDuration) *
           (enemy.warden.enraged ? arch.enrageWindup : 1.0f);
}

float recoverSeconds(const Enemy& enemy, const EnemyArchetype& arch) {
    const float rest = axeTiming(enemy.warden.blow).recover;
    return enemy.warden.enraged && enemy.warden.blow != AxeBlow::Kick ? rest * arch.enrageRest : rest;
}

bool axeInReach(const Enemy& enemy, const EnemyArchetype& arch, nu::Vec3 target) {
    const nu::Vec3 to{target.x - enemy.position.x, 0.0f, target.z - enemy.position.z};
    const float ahead = glm::dot(to, enemy.lungeDir);
    if (enemy.warden.blow == AxeBlow::Kick) {
        return glm::length(to) <= arch.kickRange; // whichever side of him: he comes round with it
    }
    if (ahead < 0.0f) {
        return false;
    }
    if (enemy.warden.blow != AxeBlow::Chop) {
        return glm::length(to) <= arch.sweepReach;
    }
    return glm::length(to - enemy.lungeDir * std::min(ahead, arch.slamReach)) <= arch.slamRadius;
}

float secondsToLand(const Enemy& enemy, AxeBlow blow, const EnemyArchetype& arch) {
    Enemy mine;
    mine.type = enemy.type;
    mine.warden.blow = blow;
    mine.warden.enraged = enemy.warden.enraged;
    return windupSeconds(mine, arch) + axeTiming(blow).contact;
}

float secondsToContact(const Enemy& enemy) {
    const AxeTiming timing = axeTiming(enemy.warden.blow);
    if (enemy.windingUp) {
        return enemy.windupTimer + timing.contact;
    }
    if (enemy.ai == EnemyAiState::Lunge) {
        const float left = enemy.lungeTimer - (timing.swing - timing.contact);
        return left > 0.0f ? left : -1.0f;
    }
    return -1.0f;
}

bool mayStrike(const Enemy& enemy, AxeBlow blow, const Enemy& brother, const EnemyArchetype& arch) {
    const float his = secondsToContact(brother);
    return his < 0.0f || std::abs(secondsToLand(enemy, blow, arch) - his) >= arch.strikeGap;
}

nu::Vec3 flankSpot(nu::Vec3 self, nu::Vec3 brother, nu::Vec3 target, float ring) {
    constexpr float kFarEnough = 0.5f; // radians short of right behind him: there he can stay
    constexpr float kStep = 0.8f;      // no farther round at once, or the way would lead through him
    const float at = std::atan2(self.x - target.x, self.z - target.z);
    const float far = std::atan2(target.x - brother.x, target.z - brother.z);
    const float off = std::remainder(far - at, 6.2831853f);
    const float to = std::abs(off) <= kFarEnough ? at : at + std::clamp(off, -kStep, kStep);
    return {target.x + ring * std::sin(to), target.y, target.z + ring * std::cos(to)};
}

bool lanternDraws(nu::Vec3 shot, nu::Vec3 direction, nu::Vec3 glass, nu::Vec3 front, float reach) {
    constexpr float kWide = 2.6f; // it would pass this close by
    const nu::Vec3 to = glass - shot;
    const float ahead = glm::dot(to, direction);
    return ahead > 0.0f && glm::dot(to, to) <= reach * reach && glm::dot(to, front) < 0.0f &&
           glm::length(to - direction * ahead) <= kWide;
}

void dropLantern(WardenState& warden) {
    warden.lantern = LanternMove::Down;
    warden.lanternTime = 0.0f;
    warden.spill = false;
}

void enrageSurvivor(Enemy& e) {
    dropLantern(e.warden);
    dropSnare(e.warden);
    e.warden.kickCooldown = e.warden.lanternCooldown = 0.0f;
    e.warden.pressing = true;
    e.warden.enraged = true;
    e.warden.roarLeft = kWardenRoar;
    e.warden.sweepNext = true;
    e.windingUp = false;
    e.windupTimer = e.windupFlashTimer = e.staggerTimer = 0.0f;
    e.pace = e.yawRate = e.attackCooldown = 0.0f;
    e.lungeTimer = e.recoverTimer = 0.0f;
    e.ai = EnemyAiState::Chase;
}

bool wardensDefeated(std::span<const Enemy> enemies) {
    bool fallen[2]{};
    for (const Enemy& e : enemies) {
        if (e.type == EnemyType::Warden && !e.alive) {
            fallen[e.warden.mirrored ? 1 : 0] = true;
        }
    }
    return fallen[0] && fallen[1];
}

} // namespace nine
