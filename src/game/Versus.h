#pragma once

#include "game/DoodleRollback.h"
#include "game/DoodleScene.h"
#include "game/DungeonGame.h"
#include "game/Leaderboard.h"
#include "game/LevelFormat.h"
#include "net/Rollback.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace IKore::game {

struct VersusStanding {
    int player = 0;
    float progress = 0.0f;
    int coinsCollected = 0;
    bool finished = false;
    bool won = false;
    bool lost = false;
};

struct VersusResult {
    bool decided = false;
    int winner = -1;
    int winnerClearStep = -1;
    int clearStep[2] = {-1, -1};
    bool lost[2] = {false, false};
};

inline float versusProgress(const DungeonGame& g) noexcept { return detail::raceProgress(g); }

namespace detail {

struct LockstepOutcome {
    bool ok = false;
    int winner = -1;
    int winnerClearStep = -1;
    std::vector<int> clearStep;
    std::vector<char> lost;
    std::vector<float> progress;
};

inline LockstepOutcome simulateLockstep(const std::string& levelJson, float dt,
                                        const std::vector<std::vector<GameInput>>& traces) {
    LockstepOutcome out;
    const std::size_t n = traces.size();
    if (n == 0) return out;

    LevelSpec spec;
    if (!fromLevelJson(levelJson, spec)) return out;
    std::vector<DungeonGame> games(n, loadGame(convert(spec)));
    out.clearStep.assign(n, -1);
    out.lost.assign(n, 0);

    std::size_t totalSteps = 0;
    for (const auto& tr : traces) totalSteps = std::max(totalSteps, tr.size());

    bool cleared = false;
    for (std::size_t step = 0; step < totalSteps && !cleared; ++step) {
        for (std::size_t p = 0; p < n; ++p) {
            if (games[p].status == GameStatus::Playing) {
                const GameInput cmd = step < traces[p].size() ? traces[p][step] : GameInput{};
                games[p].update(cmd, dt);
            }
            if (out.clearStep[p] < 0 && games[p].won()) {
                out.clearStep[p] = static_cast<int>(step) + 1;
                cleared = true;
            }
            out.lost[p] = games[p].lost() ? 1 : 0;
        }
    }

    out.progress.resize(n);
    for (std::size_t p = 0; p < n; ++p) {
        out.progress[p] = raceProgress(games[p]);
        const int cs = out.clearStep[p];
        if (cs >= 0 && (out.winner < 0 || cs < out.winnerClearStep)) {
            out.winner = static_cast<int>(p);
            out.winnerClearStep = cs;
        }
    }
    out.ok = true;
    return out;
}

class RollbackMatchCore {
public:
    RollbackMatchCore(const std::string& levelJson, int localPlayer, int numPlayers, float dt,
                      int maxRollbackFrames, int minPlayers, int maxPlayers)
        : dt_(dt), local_(localPlayer), players_(numPlayers), level_(levelJson) {
        if (numPlayers < minPlayers || numPlayers > maxPlayers) return;
        if (localPlayer < 0 || localPlayer >= numPlayers) return;
        DoodleNetState init = makeDoodleNetState(levelJson, numPlayers);
        if (static_cast<int>(init.games.size()) != numPlayers) return;
        log_.assign(static_cast<std::size_t>(numPlayers), {});
        present_.assign(static_cast<std::size_t>(numPlayers), {});
        session_ = std::make_unique<net::RollbackSession<DoodleNetState, GameInput>>(
            numPlayers, localPlayer, std::move(init), makeDoodleStepFn(dt), maxRollbackFrames);
        valid_ = true;
    }

    bool valid() const noexcept { return valid_; }
    int players() const noexcept { return players_; }
    int localPlayer() const noexcept { return local_; }
    float dt() const noexcept { return dt_; }
    const std::string& level() const noexcept { return level_; }
    int currentFrame() const noexcept { return valid_ ? session_->currentFrame() : 0; }
    int rollbackCount() const noexcept { return valid_ ? session_->rollbackCount() : 0; }
    const DoodleNetState& state() const { return session_->state(); }

    void advance(const GameInput& localInput) {
        if (!valid_) return;
        storeInput(local_, session_->currentFrame(), localInput);
        session_->advanceFrame(localInput);
    }

    void addRemoteInput(int player, int frame, const GameInput& input) {
        if (!valid_ || frame < 0 || player < 0 || player >= players_) return;
        storeInput(player, frame, input);
        session_->addRemoteInput(player, frame, input);
    }

    VersusStanding standing(int player) const {
        VersusStanding s;
        s.player = player;
        if (!valid_ || player < 0 || player >= players_) return s;
        const DungeonGame& g = session_->state().games[static_cast<std::size_t>(player)];
        s.progress = raceProgress(g);
        s.coinsCollected = g.coinsCollected;
        s.finished = g.status != GameStatus::Playing;
        s.won = g.won();
        s.lost = g.lost();
        return s;
    }

    std::vector<GameInput> confirmedInputs(int player) const {
        if (!valid_ || player < 0 || player >= players_) return {};
        const std::size_t len = confirmedPrefixLen();
        const auto& src = log_[static_cast<std::size_t>(player)];
        return {src.begin(), src.begin() + static_cast<std::ptrdiff_t>(len)};
    }

    std::vector<std::vector<GameInput>> allConfirmedInputs() const {
        std::vector<std::vector<GameInput>> all;
        if (!valid_) return all;
        all.reserve(static_cast<std::size_t>(players_));
        const std::size_t len = confirmedPrefixLen();
        for (int p = 0; p < players_; ++p) {
            const auto& src = log_[static_cast<std::size_t>(p)];
            all.emplace_back(src.begin(), src.begin() + static_cast<std::ptrdiff_t>(len));
        }
        return all;
    }

private:
    void storeInput(int player, int frame, const GameInput& input) {
        const auto p = static_cast<std::size_t>(player);
        const auto f = static_cast<std::size_t>(frame);
        if (log_[p].size() <= f) {
            log_[p].resize(f + 1);
            present_[p].resize(f + 1, 0);
        }
        log_[p][f] = input;
        present_[p][f] = 1;
    }

    std::size_t confirmedPrefixLen() const noexcept {
        std::size_t bound = present_.empty() ? 0 : present_[0].size();
        for (const auto& flags : present_) bound = std::min(bound, flags.size());
        for (std::size_t f = 0; f < bound; ++f) {
            for (const auto& flags : present_) {
                if (!flags[f]) return f;
            }
        }
        return bound;
    }

    float dt_;
    int local_;
    int players_;
    std::string level_;
    bool valid_ = false;
    std::vector<std::vector<GameInput>> log_;
    std::vector<std::vector<std::uint8_t>> present_;
    std::unique_ptr<net::RollbackSession<DoodleNetState, GameInput>> session_;
};

} // namespace detail

inline VersusResult replayVersus(const std::string& levelJson, float dt,
                                 const std::vector<GameInput>& in0,
                                 const std::vector<GameInput>& in1) {
    const auto sim = detail::simulateLockstep(levelJson, dt, {in0, in1});
    if (!sim.ok) return {};
    VersusResult res;
    res.decided = sim.winner >= 0;
    res.winner = sim.winner;
    res.winnerClearStep = sim.winnerClearStep;
    res.clearStep[0] = sim.clearStep[0];
    res.clearStep[1] = sim.clearStep[1];
    res.lost[0] = sim.lost[0] != 0;
    res.lost[1] = sim.lost[1] != 0;
    return res;
}

struct MatchRecord {
    std::string levelJson;
    double dt = 1.0 / 60.0;
    std::vector<GameInput> inputs0;
    std::vector<GameInput> inputs1;
    int claimedWinner = -1;
};

inline bool verifyMatch(const MatchRecord& rec, VersusResult& out) {
    out = replayVersus(rec.levelJson, static_cast<float>(rec.dt), rec.inputs0, rec.inputs1);
    return out.decided && out.winner == rec.claimedWinner;
}

class Versus {
public:
    Versus(const std::string& levelJson, int localPlayer, float dt, int maxRollbackFrames = 256)
        : core_(levelJson, localPlayer, 2, dt, maxRollbackFrames, 2, 2) {}

    bool valid() const noexcept { return core_.valid(); }
    int localPlayer() const noexcept { return core_.localPlayer(); }
    int currentFrame() const noexcept { return core_.currentFrame(); }
    int rollbackCount() const noexcept { return core_.rollbackCount(); }

    void advance(const GameInput& localInput) { core_.advance(localInput); }
    void addRemoteInput(int player, int frame, const GameInput& input) {
        core_.addRemoteInput(player, frame, input);
    }

    const DoodleNetState& state() const { return core_.state(); }
    VersusStanding standing(int player) const { return core_.standing(player); }

    // 1 = player 0 ahead, -1 = player 1 ahead, 0 = tie.
    int liveLeader() const {
        const float delta = standing(0).progress - standing(1).progress;
        if (delta > 1e-4f) return 1;
        if (delta < -1e-4f) return -1;
        return 0;
    }

    std::vector<GameInput> confirmedInputs(int player) const { return core_.confirmedInputs(player); }

    RunTrace trace(int player) const { return {static_cast<double>(core_.dt()), confirmedInputs(player)}; }

    VersusResult result() const {
        if (!valid()) return {};
        return replayVersus(core_.level(), core_.dt(), confirmedInputs(0), confirmedInputs(1));
    }

    bool decided() const { return result().decided; }

    MatchRecord record() const {
        return {core_.level(), static_cast<double>(core_.dt()), confirmedInputs(0), confirmedInputs(1),
                result().winner};
    }

private:
    detail::RollbackMatchCore core_;
};

} // namespace IKore::game
