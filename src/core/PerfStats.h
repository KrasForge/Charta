#pragma once

#include <algorithm>
#include <cstddef>
#include <deque>
#include <numeric>
#include <vector>

#if defined(__linux__)
#include <fstream>
#include <unistd.h>
#endif

namespace IKore {

class PerfStats {
public:
    explicit PerfStats(std::size_t historyCapacity = 120)
        : cap_(std::max<std::size_t>(1, historyCapacity)) {}

    void record(double frameSeconds) {
        const float ms = static_cast<float>(frameSeconds * 1000.0);
        window_.push_back(ms);
        if (window_.size() > cap_) window_.pop_front();
        latestMs_ = ms;
        ++frames_;
    }

    float lastFrameMs() const noexcept { return latestMs_; }
    double fps() const noexcept { return latestMs_ > 0.0f ? 1000.0 / latestMs_ : 0.0; }

    float avgFrameMs() const noexcept {
        if (window_.empty()) return 0.0f;
        const float total = std::accumulate(window_.begin(), window_.end(), 0.0f);
        return total / static_cast<float>(window_.size());
    }

    double avgFps() const noexcept {
        const float avg = avgFrameMs();
        return avg > 0.0f ? 1000.0 / avg : 0.0;
    }

    float minFrameMs() const noexcept {
        if (window_.empty()) return 0.0f;
        return *std::min_element(window_.begin(), window_.end());
    }

    float maxFrameMs() const noexcept {
        if (window_.empty()) return 0.0f;
        return *std::max_element(window_.begin(), window_.end());
    }

    std::size_t frameCount() const noexcept { return frames_; }
    std::size_t historySize() const noexcept { return window_.size(); }
    std::size_t capacity() const noexcept { return cap_; }
    std::vector<float> historyMs() const { return {window_.begin(), window_.end()}; }

    void reset() {
        window_.clear();
        latestMs_ = 0.0f;
        frames_ = 0;
        rssBytes_ = 0;
    }

    long memoryBytes() const noexcept { return rssBytes_; }
    void refreshMemory() { rssBytes_ = residentBytes(); }

    static long residentBytes() {
#if defined(__linux__)
        std::ifstream proc("/proc/self/statm");
        long vmPages = 0;
        long rssPages = 0;
        if (proc >> vmPages >> rssPages) {
            return rssPages * sysconf(_SC_PAGESIZE);
        }
        return 0;
#else
        return 0;
#endif
    }

private:
    std::deque<float> window_;
    std::size_t cap_ = 1;
    float latestMs_ = 0.0f;
    std::size_t frames_ = 0;
    long rssBytes_ = 0;
};

} // namespace IKore
