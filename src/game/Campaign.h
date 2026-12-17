#pragma once

#include "core/Settings.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace IKore::game {

struct CampaignLevel {
    std::string id; // Empty id defaults to "w{world}l{level}" on Campaign construction.
    std::string name;
    std::string levelJson;
};

struct CampaignWorld {
    std::string name;
    std::vector<CampaignLevel> levels;
    int requiredToAdvance = 0; // 0 requires clearing all levels in this world.
};

enum class LevelState { Locked, Unlocked, Completed };

struct LevelProgress {
    bool completed = false;
    int bestStars = 0;
    double bestTime = -1.0; // Negative indicates no recorded clear time.
};

class Campaign {
public:
    Campaign() = default;

    explicit Campaign(std::vector<CampaignWorld> worlds) : worlds_(std::move(worlds)) {
        records_.resize(worlds_.size());
        for (std::size_t w = 0; w < worlds_.size(); ++w) {
            auto& lvls = worlds_[w].levels;
            records_[w].resize(lvls.size());
            for (std::size_t l = 0; l < lvls.size(); ++l) {
                if (lvls[l].id.empty()) lvls[l].id = "w" + std::to_string(w) + "l" + std::to_string(l);
            }
        }
    }

    std::size_t worldCount() const { return worlds_.size(); }

    std::size_t levelCount(std::size_t world) const {
        return world < worlds_.size() ? worlds_[world].levels.size() : 0;
    }

    const CampaignWorld& world(std::size_t w) const { return worlds_.at(w); }

    const CampaignLevel& level(std::size_t w, std::size_t l) const { return worlds_.at(w).levels.at(l); }

    void recordClear(std::size_t world, std::size_t level, int stars, double time) {
        if (!inBounds(world, level)) return;
        LevelProgress& entry = records_[world][level];
        entry.completed = true;
        entry.bestStars = std::max(entry.bestStars, stars);
        if (time >= 0.0 && (entry.bestTime < 0.0 || time < entry.bestTime)) entry.bestTime = time;
    }

    LevelProgress progressOf(std::size_t world, std::size_t level) const {
        return inBounds(world, level) ? records_[world][level] : LevelProgress{};
    }

    bool levelCompleted(std::size_t world, std::size_t level) const {
        return inBounds(world, level) && records_[world][level].completed;
    }

    int worldClears(std::size_t world) const {
        if (world >= records_.size()) return 0;
        int cleared = 0;
        for (const auto& rec : records_[world]) {
            if (rec.completed) ++cleared;
        }
        return cleared;
    }

    bool worldUnlocked(std::size_t world) const {
        if (world >= worlds_.size()) return false;
        for (std::size_t prev = 0; prev < world; ++prev) {
            const int threshold = worlds_[prev].requiredToAdvance > 0
                                      ? worlds_[prev].requiredToAdvance
                                      : static_cast<int>(worlds_[prev].levels.size());
            if (worldClears(prev) < threshold) return false;
        }
        return true;
    }

    bool levelUnlocked(std::size_t world, std::size_t level) const {
        if (!inBounds(world, level) || !worldUnlocked(world)) return false;
        return level == 0 || records_[world][level - 1].completed;
    }

    LevelState stateOf(std::size_t world, std::size_t level) const {
        if (levelCompleted(world, level)) return LevelState::Completed;
        if (levelUnlocked(world, level)) return LevelState::Unlocked;
        return LevelState::Locked;
    }

    int totalStars() const {
        int sum = 0;
        for (const auto& row : records_) {
            for (const auto& rec : row) sum += rec.bestStars;
        }
        return sum;
    }

    void save(Settings& s) const {
        for (std::size_t w = 0; w < worlds_.size(); ++w) {
            for (std::size_t l = 0; l < worlds_[w].levels.size(); ++l) {
                const std::string base = "campaign." + worlds_[w].levels[l].id + ".";
                const LevelProgress& rec = records_[w][l];
                s.setBool(base + "done", rec.completed);
                s.setInt(base + "stars", rec.bestStars);
                s.setFloat(base + "time", static_cast<float>(rec.bestTime));
            }
        }
    }

    void load(const Settings& s) {
        for (std::size_t w = 0; w < worlds_.size(); ++w) {
            for (std::size_t l = 0; l < worlds_[w].levels.size(); ++l) {
                const std::string base = "campaign." + worlds_[w].levels[l].id + ".";
                records_[w][l] = {
                    s.getBool(base + "done", false),
                    s.getInt(base + "stars", 0),
                    static_cast<double>(s.getFloat(base + "time", -1.0f)),
                };
            }
        }
    }

    std::string serializeProgress() const {
        Settings store;
        save(store);
        return store.serialize();
    }

    void loadProgress(const std::string& text) {
        Settings store;
        store.load(text);
        load(store);
    }

private:
    bool inBounds(std::size_t world, std::size_t level) const noexcept {
        return world < records_.size() && level < records_[world].size();
    }

    std::vector<CampaignWorld> worlds_;
    std::vector<std::vector<LevelProgress>> records_;
};

} // namespace IKore::game
