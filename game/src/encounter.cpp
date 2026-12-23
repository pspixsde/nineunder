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

} // namespace nine
