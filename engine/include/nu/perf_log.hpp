#pragma once

#include "nu/render/gpu_profiler.hpp"

#include <filesystem>
#include <vector>

namespace nu {

/// Records every frame for a while, then writes a CSV and logs averages and percentiles
/// (`--perf <csv>`; see docs/ARCHITECTURE.md, Performance).
class PerfLog {
public:
    struct Frame {
        float frameMs = 0.0f;  ///< Wall time from the previous frame.
        float simMs = 0.0f;    ///< Fixed + variable updates.
        float renderMs = 0.0f; ///< onRender without the time blocked on GPU or display.
        FrameStats stats{};
    };

    void add(const Frame& frame) { frames_.push_back(frame); }
    [[nodiscard]] bool empty() const { return frames_.empty(); }
    void write(const std::filesystem::path& csv) const;

private:
    std::vector<Frame> frames_;
};

} // namespace nu
