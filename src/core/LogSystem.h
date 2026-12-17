#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <fstream>
#include <functional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace IKore {

enum class LogViewerLevel { Trace, Debug, Info, Warning, Error };

inline const char* logLevelName(LogViewerLevel level) noexcept {
    switch (level) {
        case LogViewerLevel::Trace: return "TRACE";
        case LogViewerLevel::Debug: return "DEBUG";
        case LogViewerLevel::Info: return "INFO";
        case LogViewerLevel::Warning: return "WARN";
        case LogViewerLevel::Error: return "ERROR";
    }
    return "?";
}

struct LogRecord {
    std::uint64_t index = 0;
    LogViewerLevel level = LogViewerLevel::Info;
    std::string category;
    std::string message;

    std::string format() const {
        std::string line = std::string("[") + logLevelName(level) + "]";
        if (!category.empty()) line += " [" + category + "]";
        line += " " + message;
        return line;
    }
};

class LogSystem {
public:
    using Sink = std::function<void(const LogRecord&)>;

    explicit LogSystem(std::size_t capacity = 1000) : cap_(std::max<std::size_t>(1, capacity)) {}

    void setMinLevel(LogViewerLevel level) noexcept { threshold_ = level; }
    LogViewerLevel minLevel() const noexcept { return threshold_; }

    void log(LogViewerLevel level, const std::string& category, const std::string& message) {
        const int lv = static_cast<int>(level);
        if (lv < static_cast<int>(threshold_)) return;

        LogRecord entry{seq_++, level, category, message};
        ring_.push_back(entry);
        if (ring_.size() > cap_) ring_.pop_front();
        if (!category.empty()) seenCats_.insert(category);
        if (lv >= 0 && lv < static_cast<int>(counts_.size())) ++counts_[static_cast<std::size_t>(lv)];

        if (stream_.is_open()) {
            stream_ << entry.format() << '\n';
            if (level == LogViewerLevel::Error) stream_.flush();
        }
        for (const auto& s : sinks_) {
            if (s) s(entry);
        }
    }

    void trace(const std::string& cat, const std::string& msg) { log(LogViewerLevel::Trace, cat, msg); }
    void debug(const std::string& cat, const std::string& msg) { log(LogViewerLevel::Debug, cat, msg); }
    void info(const std::string& cat, const std::string& msg) { log(LogViewerLevel::Info, cat, msg); }
    void warning(const std::string& cat, const std::string& msg) { log(LogViewerLevel::Warning, cat, msg); }
    void error(const std::string& cat, const std::string& msg) { log(LogViewerLevel::Error, cat, msg); }

    const std::deque<LogRecord>& records() const noexcept { return ring_; }
    std::uint64_t totalLogged() const noexcept { return seq_; }

    std::size_t countAtLeast(LogViewerLevel level) const noexcept {
        std::size_t sum = 0;
        const int lo = std::max(0, static_cast<int>(level));
        for (int i = lo; i < static_cast<int>(counts_.size()); ++i) {
            sum += counts_[static_cast<std::size_t>(i)];
        }
        return sum;
    }

    std::vector<std::string> categories() const {
        return {seenCats_.begin(), seenCats_.end()};
    }

    std::vector<LogRecord> filter(LogViewerLevel minLvl, const std::string& category = "") const {
        std::vector<LogRecord> out;
        for (const auto& rec : ring_) {
            if (static_cast<int>(rec.level) < static_cast<int>(minLvl)) continue;
            if (!category.empty() && rec.category != category) continue;
            out.push_back(rec);
        }
        return out;
    }

    void clear() {
        ring_.clear();
        seenCats_.clear();
    }

    int addSink(Sink sink) {
        sinks_.push_back(std::move(sink));
        return static_cast<int>(sinks_.size()) - 1;
    }

    bool openFile(const std::string& path) {
        closeFile();
        stream_.clear();
        stream_.open(path, std::ios::trunc);
        return stream_.is_open();
    }

    void closeFile() {
        if (stream_.is_open()) {
            stream_.flush();
            stream_.close();
        }
    }

    bool fileOpen() const { return stream_.is_open(); }

private:
    std::deque<LogRecord> ring_;
    std::set<std::string> seenCats_;
    std::vector<Sink> sinks_;
    std::ofstream stream_;
    std::size_t cap_ = 1;
    std::uint64_t seq_ = 0;
    LogViewerLevel threshold_ = LogViewerLevel::Trace;
    std::array<std::size_t, 5> counts_{};
};

} // namespace IKore
