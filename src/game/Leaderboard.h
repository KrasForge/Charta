#pragma once

#include "game/DoodleScene.h"
#include "game/DungeonGame.h"
#include "game/Fairness.h"
#include "game/LevelFormat.h"
#include "game/LevelShare.h"
#include "game/StarRating.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace IKore::game {

struct RunTrace {
    double dt = 1.0 / 60.0;
    std::vector<GameInput> inputs;
};

struct RunResult {
    bool won = false;
    int steps = 0;
    double clearTime = 0.0;
};

namespace detail {

// Progress metric shared by ghost races and versus standings: coins dominate, then exit proximity, then win bonus.
inline float raceProgress(const DungeonGame& g) noexcept {
    float dist = 0.0f;
    if (g.hasExit) {
        const float dx = g.exitPosition.x - g.playerPosition.x;
        const float dz = g.exitPosition.z - g.playerPosition.z;
        dist = std::sqrt(dx * dx + dz * dz);
    }
    return static_cast<float>(g.coinsCollected) * 1000.0f - dist + (g.won() ? 1e6f : 0.0f);
}

} // namespace detail

inline RunResult replayRun(const std::string& levelJson, const RunTrace& trace) {
    LevelSpec spec;
    if (!fromLevelJson(levelJson, spec)) return {};
    DungeonGame sim = loadGame(convert(spec));
    const auto stepDt = static_cast<float>(trace.dt);
    for (std::size_t idx = 0; idx < trace.inputs.size(); ++idx) {
        sim.update(trace.inputs[idx], stepDt);
        if (sim.won()) {
            const int taken = static_cast<int>(idx) + 1;
            return {true, taken, static_cast<double>(taken) * trace.dt};
        }
        if (sim.lost()) return {};
    }
    return {};
}

struct ScoreEntry {
    std::string player;
    double clearTime = 0.0;
    int steps = 0;
    std::int64_t submittedAt = 0;
    int stars = 0;
};

struct SubmitResult {
    bool accepted = false;
    bool improved = false;
    double clearTime = 0.0;
    int rank = 0;
    int stars = 0;
    std::string reason;
};

class Leaderboard {
public:
    explicit Leaderboard(double fixedDt = 1.0 / 60.0, bool enforceFairness = false)
        : fixedDt_(fixedDt), enforceFairness_(enforceFairness) {}

    std::string registerLevel(const std::string& levelJson) {
        lastRegisterReason_.clear();
        const std::string code = shareCodeFor(levelJson);
        int recordedPar = -1;
        if (enforceFairness_) {
            const FairnessResult check = checkLevelFairness(levelJson);
            if (!check.fair) {
                lastRegisterReason_ = check.reason;
                return {};
            }
            recordedPar = check.par;
        }
        auto& board = boards_[code];
        board.json = levelJson;
        if (enforceFairness_) board.par = recordedPar;
        return code;
    }

    bool fairnessEnforced() const noexcept { return enforceFairness_; }
    const std::string& lastRegisterReason() const noexcept { return lastRegisterReason_; }
    double fixedDt() const noexcept { return fixedDt_; }

    int parFor(const std::string& code) const {
        const auto it = boards_.find(code);
        return it == boards_.end() ? -1 : it->second.par;
    }

    bool hasLevel(const std::string& code) const { return boards_.find(code) != boards_.end(); }

    void setStarConfig(const StarConfig& cfg) noexcept { starCfg_ = cfg; }
    const StarConfig& starConfig() const noexcept { return starCfg_; }

    SubmitResult submit(const std::string& code, const std::string& player, const RunTrace& trace,
                        std::int64_t submittedAt, double claimedTime = -1.0) {
        SubmitResult out;
        const auto it = boards_.find(code);
        if (it == boards_.end()) {
            out.reason = "unknown level";
            return out;
        }
        if (std::fabs(trace.dt - fixedDt_) > 1e-9) {
            out.reason = "bad timestep";
            return out;
        }
        if (trace.inputs.size() > kMaxTraceSteps) {
            out.reason = "trace too long";
            return out;
        }
        const RunResult run = replayRun(it->second.json, trace);
        if (!run.won) {
            out.reason = "did not clear";
            return out;
        }
        if (claimedTime >= 0.0 && std::fabs(claimedTime - run.clearTime) > 1e-6) {
            out.reason = "desync";
            return out;
        }

        auto& board = it->second;
        out.accepted = true;
        out.clearTime = run.clearTime;
        out.stars = board.par > 0 ? starsForClear(run.clearTime, board.par, starCfg_) : 0;

        const auto row = std::find_if(board.entries.begin(), board.entries.end(),
                                      [&](const ScoreEntry& e) { return e.player == player; });
        if (row == board.entries.end()) {
            board.entries.push_back({player, run.clearTime, run.steps, submittedAt, out.stars});
            out.improved = true;
        } else if (run.clearTime < row->clearTime) {
            row->clearTime = run.clearTime;
            row->steps = run.steps;
            row->submittedAt = submittedAt;
            row->stars = out.stars;
            out.improved = true;
        }
        if (out.improved) board.traces[player] = trace;
        out.rank = rankOf(code, player);
        return out;
    }

    std::vector<ScoreEntry> top(const std::string& code, std::size_t limit = 50) const {
        const auto it = boards_.find(code);
        if (it == boards_.end()) return {};
        auto ranked = sortedEntries(it->second);
        if (ranked.size() > limit) ranked.resize(limit);
        return ranked;
    }

    int rankOf(const std::string& code, const std::string& player) const {
        const auto it = boards_.find(code);
        if (it == boards_.end()) return 0;
        const auto ranked = sortedEntries(it->second);
        for (std::size_t i = 0; i < ranked.size(); ++i) {
            if (ranked[i].player == player) return static_cast<int>(i) + 1;
        }
        return 0;
    }

    std::size_t count(const std::string& code) const {
        const auto it = boards_.find(code);
        return it == boards_.end() ? 0 : it->second.entries.size();
    }

    bool levelJson(const std::string& code, std::string& out) const {
        const auto it = boards_.find(code);
        if (it == boards_.end()) return false;
        out = it->second.json;
        return true;
    }

    bool bestTrace(const std::string& code, const std::string& player, RunTrace& out) const {
        const auto bit = boards_.find(code);
        if (bit == boards_.end()) return false;
        const auto tit = bit->second.traces.find(player);
        if (tit == bit->second.traces.end()) return false;
        out = tit->second;
        return true;
    }

    bool ghostForRank(const std::string& code, int rank, RunTrace& out, std::string& player) const {
        if (rank < 1) return false;
        const auto it = boards_.find(code);
        if (it == boards_.end()) return false;
        const auto ranked = sortedEntries(it->second);
        if (static_cast<std::size_t>(rank) > ranked.size()) return false;
        player = ranked[static_cast<std::size_t>(rank - 1)].player;
        const auto tit = it->second.traces.find(player);
        if (tit == it->second.traces.end()) return false;
        out = tit->second;
        return true;
    }

private:
    struct LevelBoard {
        std::string json;
        int par = -1;
        std::vector<ScoreEntry> entries;
        std::unordered_map<std::string, RunTrace> traces;
    };

    static std::vector<ScoreEntry> sortedEntries(const LevelBoard& board) {
        auto out = board.entries;
        std::sort(out.begin(), out.end(), [](const ScoreEntry& a, const ScoreEntry& b) {
            if (a.clearTime != b.clearTime) return a.clearTime < b.clearTime;
            if (a.submittedAt != b.submittedAt) return a.submittedAt < b.submittedAt;
            return a.player < b.player;
        });
        return out;
    }

    static constexpr std::size_t kMaxTraceSteps = 1000000;
    double fixedDt_;
    StarConfig starCfg_{};
    bool enforceFairness_ = false;
    std::string lastRegisterReason_;
    std::unordered_map<std::string, LevelBoard> boards_;
};

} // namespace IKore::game
