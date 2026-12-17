#pragma once

#include "game/GhostReplay.h"
#include "game/Leaderboard.h"
#include "game/Versus.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace IKore::game {

struct Replay {
    std::string levelJson;
    double dt = 1.0 / 60.0;
    std::vector<std::vector<GameInput>> traces;
    int claimedWinner = -1; // versus: winner index; single run: 0 = cleared, -1 = not cleared.
};

inline Replay makeRunReplay(const std::string& levelJson, const RunTrace& trace) {
    const bool cleared = replayRun(levelJson, trace).won;
    return {levelJson, trace.dt, {trace.inputs}, cleared ? 0 : -1};
}

inline Replay makeVersusReplay(const MatchRecord& rec) {
    return {rec.levelJson, rec.dt, {rec.inputs0, rec.inputs1}, rec.claimedWinner};
}

inline bool verifyReplay(const Replay& r) {
    if (r.traces.size() >= 2) {
        const VersusResult vr =
            replayVersus(r.levelJson, static_cast<float>(r.dt), r.traces[0], r.traces[1]);
        return vr.decided && vr.winner == r.claimedWinner;
    }
    if (r.traces.size() == 1) {
        return replayRun(r.levelJson, {r.dt, r.traces[0]}).won == (r.claimedWinner == 0);
    }
    return false;
}

inline const std::string& replaySharePrefix() {
    static const std::string kPrefix = "DDR1:";
    return kPrefix;
}

// Wire payload: LE f64 dt, u32 claimedWinner, u32 traceCount, u32 levelLen, levelJson bytes, then traces.
inline std::string encodeReplay(const Replay& r) {
    detail::BinWriter writer;
    writer.writeF64(r.dt);
    writer.writeU32(static_cast<std::uint32_t>(r.claimedWinner));
    writer.writeU32(static_cast<std::uint32_t>(r.traces.size()));
    writer.writeU32(static_cast<std::uint32_t>(r.levelJson.size()));
    writer.writeBytes(r.levelJson);
    for (const auto& tr : r.traces) writer.writeInputs(tr);
    return detail::encodeEnvelope(replaySharePrefix(), r.levelJson, "DR-", writer.take());
}

inline bool decodeReplay(const std::string& share, Replay& out) {
    detail::ShareEnvelope env;
    if (!detail::decodeEnvelope(share, replaySharePrefix(), "DR-", env)) return false;

    detail::BinReader reader(env.payload);
    Replay parsed;
    std::uint32_t winnerRaw = 0;
    std::uint32_t traceCount = 0;
    std::uint32_t levelLen = 0;
    if (!reader.readF64(parsed.dt) || !reader.readU32(winnerRaw) || !reader.readU32(traceCount) ||
        !reader.readU32(levelLen)) {
        return false;
    }
    parsed.claimedWinner = static_cast<int>(winnerRaw);
    if (!reader.readBytes(levelLen, parsed.levelJson)) return false;
    if (traceCount > 8u) return false;

    parsed.traces.reserve(traceCount);
    for (std::uint32_t t = 0; t < traceCount; ++t) {
        std::vector<GameInput> tr;
        if (!reader.readInputs(tr)) return false;
        parsed.traces.push_back(std::move(tr));
    }
    if (!reader.eof() || shareCodeFor(parsed.levelJson) != env.levelCode) return false;
    out = std::move(parsed);
    return true;
}

class ReplayPlayer {
public:
    explicit ReplayPlayer(const Replay& replay) : replay_(replay) {
        LevelSpec spec;
        if (replay.traces.empty() || !fromLevelJson(replay.levelJson, spec)) return;
        games_.assign(replay.traces.size(), loadGame(convert(spec)));
        for (const auto& tr : replay.traces) maxTicks_ = std::max(maxTicks_, tr.size());
        valid_ = true;
    }

    bool valid() const noexcept { return valid_; }
    int players() const noexcept { return static_cast<int>(games_.size()); }
    std::size_t tick() const noexcept { return tick_; }
    const DungeonGame& game(int player) const { return games_[static_cast<std::size_t>(player)]; }
    bool finished() const noexcept { return !valid_ || tick_ >= maxTicks_; }

    bool step() {
        if (finished()) return false;
        const auto stepDt = static_cast<float>(replay_.dt);
        for (std::size_t p = 0; p < games_.size(); ++p) {
            if (games_[p].status == GameStatus::Playing && tick_ < replay_.traces[p].size()) {
                games_[p].update(replay_.traces[p][tick_], stepDt);
            }
        }
        ++tick_;
        return true;
    }

    void playToEnd() {
        while (step()) {}
    }

private:
    Replay replay_;
    std::vector<DungeonGame> games_;
    std::size_t tick_ = 0;
    std::size_t maxTicks_ = 0;
    bool valid_ = false;
};

} // namespace IKore::game
