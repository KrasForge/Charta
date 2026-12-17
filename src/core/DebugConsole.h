#pragma once

#include "core/detail/TextUtil.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace IKore {

class DebugConsole {
public:
    using Handler = std::function<std::string(const std::vector<std::string>&)>;

    explicit DebugConsole(std::size_t scrollbackCapacity = 1000)
        : limit_(std::max<std::size_t>(1, scrollbackCapacity)) {
        registerCommand("help", "list commands", [this](const std::vector<std::string>&) {
            std::string listing = "commands:";
            for (const auto& [cmd, spec] : commands_) {
                listing += "\n  " + cmd + " - " + spec.summary;
            }
            return listing;
        });
        registerCommand("clear", "clear the console", [this](const std::vector<std::string>&) {
            clear();
            return std::string{};
        });
    }

    void registerCommand(const std::string& name, const std::string& help, Handler handler) {
        commands_[name] = Entry{help, std::move(handler)};
    }

    bool hasCommand(const std::string& name) const { return commands_.find(name) != commands_.end(); }

    std::vector<std::string> commandNames() const {
        std::vector<std::string> names;
        names.reserve(commands_.size());
        for (const auto& [cmd, _] : commands_) names.push_back(cmd);
        return names;
    }

    std::string execute(const std::string& line) {
        cursor_ = -1;
        const std::string clean = charta_internal::trimSpace(line);
        if (clean.empty()) return {};

        print("> " + clean);
        history_.push_back(clean);

        const auto parts = tokenize(clean);
        if (parts.empty()) return {};

        const auto it = commands_.find(parts.front());
        if (it == commands_.end()) {
            print("unknown command: " + parts.front() + " (type 'help')");
            return {};
        }

        const std::vector<std::string> args(parts.begin() + 1, parts.end());
        const std::string reply = it->second.fn ? it->second.fn(args) : std::string{};
        if (!reply.empty()) print(reply);
        return reply;
    }

    void print(const std::string& text) {
        scrollback_.push_back(text);
        if (scrollback_.size() > limit_) scrollback_.pop_front();
    }

    void clear() { scrollback_.clear(); }
    const std::deque<std::string>& lines() const { return scrollback_; }

    std::string historyPrev() {
        if (history_.empty()) return {};
        cursor_ = (cursor_ < 0) ? static_cast<int>(history_.size()) - 1 : std::max(0, cursor_ - 1);
        return history_[static_cast<std::size_t>(cursor_)];
    }

    std::string historyNext() {
        if (cursor_ < 0) return {};
        if (cursor_ + 1 < static_cast<int>(history_.size())) {
            ++cursor_;
            return history_[static_cast<std::size_t>(cursor_)];
        }
        cursor_ = -1;
        return {};
    }

    std::vector<std::string> matches(const std::string& prefix) const {
        std::vector<std::string> found;
        for (const auto& [cmd, _] : commands_) {
            if (cmd.rfind(prefix, 0) == 0) found.push_back(cmd);
        }
        return found;
    }

    std::string complete(const std::string& prefix) const {
        const auto hits = matches(prefix);
        if (hits.empty()) return prefix;
        std::string shared = hits.front();
        for (std::size_t i = 1; i < hits.size(); ++i) {
            std::size_t n = 0;
            const std::size_t cap = std::min(shared.size(), hits[i].size());
            while (n < cap && shared[n] == hits[i][n]) ++n;
            shared.resize(n);
        }
        return shared.size() >= prefix.size() ? shared : prefix;
    }

    static std::vector<std::string> tokenize(const std::string& input) {
        std::vector<std::string> tokens;
        std::string buf;
        bool quoted = false;
        bool open = false;
        const auto flush = [&]() {
            tokens.push_back(std::move(buf));
            buf.clear();
            open = false;
        };
        for (char ch : input) {
            if (quoted) {
                if (ch == '"') {
                    quoted = false;
                    flush();
                } else {
                    buf.push_back(ch);
                }
            } else if (ch == '"') {
                quoted = true;
                open = true;
            } else if (std::isspace(static_cast<unsigned char>(ch))) {
                if (open) flush();
            } else {
                buf.push_back(ch);
                open = true;
            }
        }
        if (open) flush();
        return tokens;
    }

private:
    struct Entry {
        std::string summary;
        Handler fn;
    };

    std::map<std::string, Entry> commands_;
    std::deque<std::string> scrollback_;
    std::vector<std::string> history_;
    std::size_t limit_ = 1;
    int cursor_ = -1;
};

} // namespace IKore
