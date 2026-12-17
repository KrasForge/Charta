#pragma once

#include "game/DoodleRollback.h"
#include "game/DoodleScene.h"
#include "game/DungeonGame.h"
#include "game/LevelFormat.h"
#include "game/Versus.h"
#include "net/Rollback.h"

#include <algorithm>
#include <cstddef>
#include <numeric>
#include <string>
#include <utility>
#include <vector>

namespace IKore::game {

struct FFAResult {
    bool decided = false;
    int winner = -1;
    int winnerClearStep = -1;
    std::vector<int> clearStep;
    std::vector<char> lost;
    std::vector<int> standings;

    int players() const noexcept { return static_cast<int>(clearStep.size()); }
};

inline FFAResult replayFFA(const std::string& levelJson, float dt,
                           const std::vector<std::vector<GameInput>>& inputs) {
    auto sim = detail::simulateLockstep(levelJson, dt, inputs);
    if (!sim.ok) return {};

    const std::size_t n = sim.clearStep.size();
    FFAResult res;
    res.decided = sim.winner >= 0;
    res.winner = sim.winner;
    res.winnerClearStep = sim.winnerClearStep;
    res.clearStep = std::move(sim.clearStep);
    res.lost = std::move(sim.lost);
    res.standings.resize(n);
    std::iota(res.standings.begin(), res.standings.end(), 0);

    std::stable_sort(res.standings.begin(), res.standings.end(), [&](int a, int b) {
        const int ca = res.clearStep[static_cast<std::size_t>(a)];
        const int cb = res.clearStep[static_cast<std::size_t>(b)];
        if ((ca >= 0) != (cb >= 0)) return ca >= 0;
        if (ca >= 0) return ca != cb ? ca < cb : a < b;
        const float pa = sim.progress[static_cast<std::size_t>(a)];
        const float pb = sim.progress[static_cast<std::size_t>(b)];
        return pa != pb ? pa > pb : a < b;
    });
    return res;
}

struct FFAMatchRecord {
    std::string levelJson;
    double dt = 1.0 / 60.0;
    std::vector<std::vector<GameInput>> inputs;
    int claimedWinner = -1;
};

inline bool verifyFFA(const FFAMatchRecord& rec, FFAResult& out) {
    out = replayFFA(rec.levelJson, static_cast<float>(rec.dt), rec.inputs);
    return out.decided && out.winner == rec.claimedWinner;
}

class VersusFFA {
public:
    VersusFFA(const std::string& levelJson, int localPlayer, int numPlayers, float dt,
              int maxRollbackFrames = 256)
        : core_(levelJson, localPlayer, numPlayers, dt, maxRollbackFrames, 2, 4) {}

    bool valid() const noexcept { return core_.valid(); }
    int players() const noexcept { return core_.players(); }
    int localPlayer() const noexcept { return core_.localPlayer(); }
    int currentFrame() const noexcept { return core_.currentFrame(); }
    int rollbackCount() const noexcept { return core_.rollbackCount(); }

    void advance(const GameInput& localInput) { core_.advance(localInput); }
    void addRemoteInput(int player, int frame, const GameInput& input) {
        core_.addRemoteInput(player, frame, input);
    }

    const DoodleNetState& state() const { return core_.state(); }
    VersusStanding standing(int player) const { return core_.standing(player); }

    std::vector<VersusStanding> standings() const {
        std::vector<VersusStanding> ranked;
        const int count = players();
        if (count > 0) ranked.reserve(static_cast<std::size_t>(count));
        for (int p = 0; p < count; ++p) ranked.push_back(standing(p));
        std::stable_sort(ranked.begin(), ranked.end(), [](const VersusStanding& a, const VersusStanding& b) {
            return a.progress != b.progress ? a.progress > b.progress : a.player < b.player;
        });
        return ranked;
    }

    std::vector<GameInput> confirmedInputs(int player) const { return core_.confirmedInputs(player); }

    FFAResult result() const {
        if (!valid()) return {};
        return replayFFA(core_.level(), core_.dt(), core_.allConfirmedInputs());
    }

    bool decided() const { return result().decided; }

    FFAMatchRecord record() const {
        return {core_.level(), static_cast<double>(core_.dt()), core_.allConfirmedInputs(),
                result().winner};
    }

private:
    detail::RollbackMatchCore core_;
};

} // namespace IKore::game
