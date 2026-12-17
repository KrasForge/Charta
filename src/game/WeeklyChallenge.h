#pragma once

#include "game/Fairness.h"
#include "game/Leaderboard.h"
#include "game/LevelCatalog.h"
#include "game/LevelShare.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace IKore::game {

inline constexpr std::int64_t kSecondsPerWeek = 604800;

struct WeeklyChallengeInfo {
    bool valid = false;
    int weekIndex = 0;
    std::string prompt;
    LevelEntry level;
    std::int64_t weekStart = 0;
    std::int64_t weekEnd = 0;
    std::int64_t timeRemaining = 0;
};

class WeeklyChallenge {
public:
    explicit WeeklyChallenge(std::int64_t secondsPerWeek = kSecondsPerWeek, std::int64_t epoch = 0,
                             double fixedDt = 1.0 / 60.0, bool enforceFairness = false)
        : period_(secondsPerWeek > 0 ? secondsPerWeek : kSecondsPerWeek),
          epoch_(epoch),
          fixedDt_(fixedDt),
          enforceFairness_(enforceFairness) {}

    int weekIndexAt(std::int64_t now) const noexcept {
        const std::int64_t delta = now - epoch_;
        std::int64_t q = delta / period_;
        if (delta % period_ < 0) --q;
        return static_cast<int>(q);
    }

    std::int64_t weekStart(int weekIndex) const noexcept {
        return epoch_ + static_cast<std::int64_t>(weekIndex) * period_;
    }

    std::int64_t weekEnd(int weekIndex) const noexcept { return weekStart(weekIndex) + period_; }
    std::int64_t timeRemaining(std::int64_t now) const noexcept { return weekEnd(weekIndexAt(now)) - now; }
    double fixedDt() const noexcept { return fixedDt_; }

    static bool selectFeatured(const LevelCatalog& catalog, int weekIndex, LevelEntry& out) {
        const std::size_t total = catalog.size();
        if (total == 0) return false;
        auto entries = catalog.browseNew(total);
        std::sort(entries.begin(), entries.end(), [](const LevelEntry& a, const LevelEntry& b) {
            if (a.stars != b.stars) return a.stars > b.stars;
            if (a.publishedAt != b.publishedAt) return a.publishedAt > b.publishedAt;
            return a.code < b.code;
        });
        const int span = static_cast<int>(entries.size());
        const int slot = ((weekIndex % span) + span) % span;
        out = entries[static_cast<std::size_t>(slot)];
        return true;
    }

    WeeklyChallengeInfo current(const LevelCatalog& catalog, std::int64_t now) const {
        WeeklyChallengeInfo info;
        info.weekIndex = weekIndexAt(now);
        info.prompt = LevelCatalog::weeklyPrompt(info.weekIndex);
        info.weekStart = weekStart(info.weekIndex);
        info.weekEnd = weekEnd(info.weekIndex);
        info.timeRemaining = info.weekEnd - now;
        info.valid = selectFeatured(catalog, info.weekIndex, info.level);
        return info;
    }

    static std::string challengeLevelCode(const LevelEntry& level) { return shareCodeFor(level.levelJson); }

    FairnessResult featuredFairness(const LevelCatalog& catalog, std::int64_t now) const {
        const WeeklyChallengeInfo info = current(catalog, now);
        if (!info.valid) {
            FairnessResult fail;
            fail.reason = "no featured level";
            return fail;
        }
        return checkLevelFairness(info.level.levelJson);
    }

    SubmitResult submit(const LevelCatalog& catalog, std::int64_t now, const std::string& player,
                        const RunTrace& trace, std::int64_t submittedAt, double claimedTime = -1.0) {
        const WeeklyChallengeInfo info = current(catalog, now);
        if (!info.valid) {
            SubmitResult fail;
            fail.reason = "no featured level";
            return fail;
        }
        auto [it, created] =
            weeks_.try_emplace(info.weekIndex, WeekBoard{Leaderboard(fixedDt_, enforceFairness_), {}});
        (void)created;
        const std::string code = it->second.board.registerLevel(info.level.levelJson);
        it->second.code = code;
        return it->second.board.submit(code, player, trace, submittedAt, claimedTime);
    }

    std::vector<ScoreEntry> standings(int weekIndex, std::size_t limit = 50) const {
        const auto it = weeks_.find(weekIndex);
        if (it == weeks_.end()) return {};
        return it->second.board.top(it->second.code, limit);
    }

    std::vector<ScoreEntry> currentStandings(std::int64_t now, std::size_t limit = 50) const {
        return standings(weekIndexAt(now), limit);
    }

    bool hasBoard(int weekIndex) const { return weeks_.find(weekIndex) != weeks_.end(); }

private:
    struct WeekBoard {
        Leaderboard board;
        std::string code;
    };

    std::int64_t period_;
    std::int64_t epoch_;
    double fixedDt_;
    bool enforceFairness_ = false;
    std::unordered_map<int, WeekBoard> weeks_;
};

} // namespace IKore::game
