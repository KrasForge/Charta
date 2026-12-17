#pragma once

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <functional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace IKore {

class FileWatcher {
public:
    using Callback = std::function<void(const std::string& path)>;
    using ErrorHandler = std::function<void(const std::string& path, const std::string& message)>;

    FileWatcher() : onErr_(stderrReporter()) {}

    void setErrorHandler(ErrorHandler handler) {
        onErr_ = handler ? std::move(handler) : stderrReporter();
    }

    std::size_t watch(const std::string& path, Callback onChange) {
        WatchItem item;
        item.id = nextId_++;
        item.target = std::filesystem::path(path);
        item.cb = std::move(onChange);

        std::error_code ec;
        const auto stamp = std::filesystem::last_write_time(item.target, ec);
        if (!ec) {
            item.present = true;
            item.mtime = stamp;
        }
        items_.push_back(std::move(item));
        return items_.back().id;
    }

    bool unwatch(std::size_t id) {
        const auto before = items_.size();
        items_.erase(std::remove_if(items_.begin(), items_.end(),
                                    [id](const WatchItem& w) { return w.id == id; }),
                     items_.end());
        return items_.size() != before;
    }

    void poll() {
        for (auto& item : items_) {
            std::error_code ec;
            const bool alive = std::filesystem::exists(item.target, ec);
            if (ec) {
                emitError(item.target, "could not stat file");
                continue;
            }
            if (!alive) {
                item.present = false;
                continue;
            }
            const auto stamp = std::filesystem::last_write_time(item.target, ec);
            if (ec) {
                emitError(item.target, "could not read modification time");
                continue;
            }
            if (!item.present || stamp > item.mtime) {
                item.present = true;
                item.mtime = stamp;
                invoke(item);
            }
        }
    }

    std::size_t count() const noexcept { return items_.size(); }

private:
    struct WatchItem {
        std::size_t id = 0;
        std::filesystem::path target;
        Callback cb;
        std::filesystem::file_time_type mtime{};
        bool present = false;
    };

    void invoke(const WatchItem& item) {
        if (!item.cb) return;
        try {
            item.cb(item.target.string());
        } catch (const std::exception& e) {
            emitError(item.target, std::string("reload failed: ") + e.what());
        } catch (...) {
            emitError(item.target, "reload failed: unknown error");
        }
    }

    void emitError(const std::filesystem::path& p, const std::string& msg) {
        if (onErr_) onErr_(p.string(), msg);
    }

    static ErrorHandler stderrReporter() {
        return [](const std::string& p, const std::string& msg) {
            std::fprintf(stderr, "[FileWatcher] %s: %s\n", p.c_str(), msg.c_str());
        };
    }

    std::vector<WatchItem> items_;
    std::size_t nextId_ = 1;
    ErrorHandler onErr_;
};

} // namespace IKore
