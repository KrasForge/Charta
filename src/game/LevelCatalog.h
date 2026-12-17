#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace IKore::game {

struct LevelEntry {
    std::string code;
    std::string author;
    std::string title;
    std::string levelJson;
    std::int64_t publishedAt = 0;
    int stars = 0;
    int plays = 0;
};

class LevelCatalog {
public:
    std::string publish(const std::string& author, const std::string& title, const std::string& levelJson,
                        std::int64_t publishedAt) {
        const std::size_t slot = items_.size();
        std::string id = encodeSeq(slot);
        byCode_.emplace(id, slot);
        items_.push_back({id, author, title, levelJson, publishedAt, 0, 0});
        return id;
    }

    const LevelEntry* getByCode(const std::string& code) const {
        const auto it = byCode_.find(code);
        return it == byCode_.end() ? nullptr : &items_[it->second];
    }

    bool star(const std::string& code) {
        const auto it = byCode_.find(code);
        if (it == byCode_.end()) return false;
        ++items_[it->second].stars;
        return true;
    }

    bool recordPlay(const std::string& code) {
        const auto it = byCode_.find(code);
        if (it == byCode_.end()) return false;
        ++items_[it->second].plays;
        return true;
    }

    std::size_t size() const { return items_.size(); }

    std::vector<LevelEntry> browseNew(std::size_t limit = 50) const {
        return ranked(limit, [](const LevelEntry& a, const LevelEntry& b) {
            return a.publishedAt != b.publishedAt ? a.publishedAt > b.publishedAt : a.code > b.code;
        });
    }

    std::vector<LevelEntry> browseTop(std::size_t limit = 50) const {
        return ranked(limit, [](const LevelEntry& a, const LevelEntry& b) {
            return a.stars != b.stars ? a.stars > b.stars : a.publishedAt > b.publishedAt;
        });
    }

    std::vector<LevelEntry> browseHot(std::int64_t now, std::size_t limit = 50) const {
        const auto heat = [now](const LevelEntry& e) noexcept {
            const double age = std::max(0.0, static_cast<double>(now - e.publishedAt));
            return (static_cast<double>(e.stars) + 1.0) / (age + 2.0);
        };
        return ranked(limit, [&](const LevelEntry& a, const LevelEntry& b) {
            const double ha = heat(a);
            const double hb = heat(b);
            return ha != hb ? ha > hb : a.publishedAt > b.publishedAt;
        });
    }

    static std::string weeklyPrompt(int weekIndex) {
        static constexpr const char* kPrompts[6] = {
            "Draw a castle keep",    "Draw a twisting maze", "Draw a haunted manor",
            "Draw a treasure vault", "Draw a monster lair",  "Draw an island fort",
        };
        const int idx = ((weekIndex % 6) + 6) % 6;
        return kPrompts[idx];
    }

private:
    static std::string encodeSeq(std::size_t seq) {
        static constexpr char kBase36[] = "0123456789abcdefghijklmnopqrstuvwxyz";
        std::string digits(6, '0');
        std::uint64_t v = static_cast<std::uint64_t>(seq);
        for (int pos = 5; pos >= 0; --pos) {
            digits[static_cast<std::size_t>(pos)] = kBase36[v % 36u];
            v /= 36u;
        }
        while (v > 0) {
            digits.insert(digits.begin(), kBase36[v % 36u]);
            v /= 36u;
        }
        return "DD-" + digits;
    }

    template <typename Cmp>
    std::vector<LevelEntry> ranked(std::size_t limit, Cmp cmp) const {
        auto copy = items_;
        std::sort(copy.begin(), copy.end(), cmp);
        if (copy.size() > limit) copy.resize(limit);
        return copy;
    }

    std::vector<LevelEntry> items_;
    std::unordered_map<std::string, std::size_t> byCode_;
};

} // namespace IKore::game
