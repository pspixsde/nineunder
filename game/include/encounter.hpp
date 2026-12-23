#pragma once

#include "tuning.hpp"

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

} // namespace nine
