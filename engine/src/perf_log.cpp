#include "nu/perf_log.hpp"

#include "nu/core/log.hpp"

#include <algorithm>
#include <fstream>
#include <functional>

namespace nu {

void PerfLog::write(const std::filesystem::path& csv) const {
    if (frames_.empty()) {
        return;
    }
    std::ofstream out(csv);
    out << "frame_ms,sim_ms,render_ms,list_ms,record_ms,ui_ms,wait_ms,gpu_ms";
    for (const char* name : kGpuPassNames) {
        out << ",gpu_" << name;
    }
    out << ",items,draws,tris,shadow_draws,shadow_tris\n";
    for (const Frame& f : frames_) {
        const FrameStats& s = f.stats;
        out << f.frameMs << ',' << f.simMs << ',' << f.renderMs << ',' << s.listMs << ',' << s.recordMs << ',' << s.uiMs << ',' << s.waitMs << ',' << s.gpuMs;
        for (const float ms : s.passMs) {
            out << ',' << ms;
        }
        out << ',' << s.drawItems << ',' << s.drawCalls << ',' << s.triangles << ',' << s.shadowDrawCalls << ','
            << s.shadowTriangles << '\n';
    }

    const auto line = [this](const char* name, const std::function<double(const Frame&)>& get) {
        std::vector<double> v;
        v.reserve(frames_.size());
        double sum = 0.0;
        for (const Frame& f : frames_) {
            v.push_back(get(f));
            sum += v.back();
        }
        std::sort(v.begin(), v.end());
        const auto at = [&v](double p) { return v[static_cast<size_t>(p * static_cast<double>(v.size() - 1))]; };
        NU_LOG_INFO("perf {:>12}: avg {:10.2f}  p50 {:10.2f}  p95 {:10.2f}  p99 {:10.2f}  max {:10.2f}", name,
                    sum / static_cast<double>(v.size()), at(0.5), at(0.95), at(0.99), v.back());
    };
    NU_LOG_INFO("perf: {} frames -> {}", frames_.size(), csv.string());
    line("frame ms", [](const Frame& f) { return f.frameMs; });
    line("sim ms", [](const Frame& f) { return f.simMs; });
    line("render ms", [](const Frame& f) { return f.renderMs; });
    line("list ms", [](const Frame& f) { return f.stats.listMs; });
    line("record ms", [](const Frame& f) { return f.stats.recordMs; });
    line("ui ms", [](const Frame& f) { return f.stats.uiMs; });
    line("wait ms", [](const Frame& f) { return f.stats.waitMs; });
    line("gpu ms", [](const Frame& f) { return f.stats.gpuMs; });
    for (size_t i = 0; i < kGpuPassCount; ++i) {
        line(kGpuPassNames[i], [i](const Frame& f) { return f.stats.passMs[i]; });
    }
    line("draw calls", [](const Frame& f) { return f.stats.drawCalls; });
    line("k tris", [](const Frame& f) { return static_cast<double>(f.stats.triangles) / 1000.0; });
    line("shadow draws", [](const Frame& f) { return f.stats.shadowDrawCalls; });
    line("shadow ktris", [](const Frame& f) { return static_cast<double>(f.stats.shadowTriangles) / 1000.0; });
}

} // namespace nu
