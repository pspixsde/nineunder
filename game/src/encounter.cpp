#include "encounter.hpp"

#include <algorithm>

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

AxeTiming axeTiming(AxeBlow blow) {
    switch (blow) {
    case AxeBlow::Sweep: return {0.55f, 0.20f, 1.20f};
    case AxeBlow::Backhand: return {0.783f, 0.42f, 1.217f};
    default: return {0.55f, 0.30f, 1.45f};
    }
}

float windupSeconds(const Enemy& enemy, const EnemyArchetype& arch) {
    return enemy.type == EnemyType::Warden && enemy.warden.blow == AxeBlow::Sweep
               ? arch.sweepWindup : arch.windupDuration;
}

bool axeInReach(const Enemy& enemy, const EnemyArchetype& arch, nu::Vec3 target) {
    const nu::Vec3 to{target.x - enemy.position.x, 0.0f, target.z - enemy.position.z};
    const float ahead = glm::dot(to, enemy.lungeDir);
    if (ahead < 0.0f) {
        return false;
    }
    if (enemy.warden.blow != AxeBlow::Chop) {
        return glm::length(to) <= arch.sweepReach;
    }
    return glm::length(to - enemy.lungeDir * std::min(ahead, arch.slamReach)) <= arch.slamRadius;
}

void enrageSurvivor(Enemy& e) {
    e.warden.enraged = true;
    e.warden.roarLeft = kWardenRoar;
    e.warden.sweepNext = true;
    e.windingUp = false;
    e.windupTimer = e.windupFlashTimer = e.staggerTimer = 0.0f;
    e.pace = e.yawRate = e.attackCooldown = 0.0f;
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
