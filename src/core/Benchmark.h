#pragma once

#include "core/sim/DataExport.h"

#include <algorithm>
#include <cstddef>
#include <fstream>
#include <ostream>
#include <string>
#include <vector>

namespace IKore {

struct BenchmarkSample {
    double timeSeconds = 0.0;
    double frameMs = 0.0;
    double fps = 0.0;
    long memoryBytes = 0;
};

class Benchmark {
public:
    void start() {
        reset();
        active_ = true;
    }

    void stop() noexcept { active_ = false; }

    void reset() {
        samples_.clear();
        totalTime_ = 0.0;
        peakMem_ = 0;
        active_ = false;
    }

    bool capturing() const noexcept { return active_; }

    void record(double frameSeconds, long memoryBytes = 0) {
        if (!active_) return;
        totalTime_ += frameSeconds;
        const double ms = frameSeconds * 1000.0;
        samples_.push_back({totalTime_, ms, ms > 0.0 ? 1000.0 / ms : 0.0, memoryBytes});
        peakMem_ = std::max(peakMem_, memoryBytes);
    }

    std::size_t sampleCount() const noexcept { return samples_.size(); }
    const std::vector<BenchmarkSample>& samples() const noexcept { return samples_; }
    double durationSeconds() const noexcept { return totalTime_; }
    long peakMemoryBytes() const noexcept { return peakMem_; }

    double avgFrameMs() const noexcept {
        if (samples_.empty()) return 0.0;
        double acc = 0.0;
        for (const auto& s : samples_) acc += s.frameMs;
        return acc / static_cast<double>(samples_.size());
    }

    double minFrameMs() const noexcept {
        if (samples_.empty()) return 0.0;
        double best = samples_.front().frameMs;
        for (const auto& s : samples_) best = std::min(best, s.frameMs);
        return best;
    }

    double maxFrameMs() const noexcept {
        if (samples_.empty()) return 0.0;
        double best = samples_.front().frameMs;
        for (const auto& s : samples_) best = std::max(best, s.frameMs);
        return best;
    }

    double avgFps() const noexcept { return toFps(avgFrameMs()); }
    double minFps() const noexcept { return toFps(maxFrameMs()); }
    double maxFps() const noexcept { return toFps(minFrameMs()); }

    void exportTo(std::ostream& out, sim::ExportFormat format = sim::ExportFormat::Csv) const {
        sim::DataExporter exp;
        exp.begin(out, format, {"frame", "time_s", "frame_ms", "fps", "memory_bytes"});
        for (std::size_t idx = 0; idx < samples_.size(); ++idx) {
            const auto& s = samples_[idx];
            exp.record({static_cast<double>(idx), s.timeSeconds, s.frameMs, s.fps,
                        static_cast<double>(s.memoryBytes)});
        }
        exp.end();
    }

    bool exportToFile(const std::string& path, sim::ExportFormat format = sim::ExportFormat::Csv) const {
        std::ofstream file(path, std::ios::trunc);
        if (!file) return false;
        exportTo(file, format);
        return static_cast<bool>(file);
    }

private:
    static double toFps(double ms) noexcept { return ms > 0.0 ? 1000.0 / ms : 0.0; }

    std::vector<BenchmarkSample> samples_;
    double totalTime_ = 0.0;
    long peakMem_ = 0;
    bool active_ = false;
};

} // namespace IKore
