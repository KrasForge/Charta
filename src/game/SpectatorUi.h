#pragma once

#include "game/Replay.h"
#include "game/VersusFFA.h"
#include "ui/HudFramework.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace IKore::game {

inline std::string formatStanding(int rank, const VersusStanding& standing) {
    const char* suffix = standing.won ? "  WON" : (standing.lost ? "  OUT" : "");
    return std::to_string(rank) + ". P" + std::to_string(standing.player) + "  coins " +
           std::to_string(standing.coinsCollected) + suffix;
}

inline std::vector<std::string> ffaStandingsLines(const VersusFFA& match) {
    const auto ranked = match.standings();
    std::vector<std::string> out;
    out.reserve(ranked.size());
    int place = 1;
    for (const auto& entry : ranked) {
        out.push_back(formatStanding(place++, entry));
    }
    return out;
}

// Returned Hud captures match by reference and must not outlive it.
inline Hud buildFfaHud(const VersusFFA& match) {
    Hud hud;
    const float rowCount = static_cast<float>(std::max(match.players(), 1));
    hud.add(hudList("ffa_standings", HudAnchor::TopRight, {8.0f, 8.0f}, {220.0f, rowCount * 18.0f},
                    [&match] { return ffaStandingsLines(match); }));
    return hud;
}

class ReplayScrubber {
public:
    explicit ReplayScrubber(Replay replay)
        : replay_(std::move(replay)), player_(replay_), totalTicks_(computeLength(replay_)) {}

    bool valid() const { return player_.valid(); }
    int players() const { return player_.players(); }
    std::size_t tick() const { return currentTick_; }
    std::size_t length() const { return totalTicks_; }
    bool playing() const { return playing_; }
    bool atEnd() const { return currentTick_ >= totalTicks_; }

    void play() { playing_ = true; }
    void pause() { playing_ = false; }
    void togglePlay() { playing_ = !playing_; }

    void seek(std::size_t target) {
        const std::size_t dest = std::min(target, totalTicks_);
        if (dest < currentTick_) {
            player_ = ReplayPlayer(replay_);
            currentTick_ = 0;
        }
        while (currentTick_ < dest) {
            player_.step();
            ++currentTick_;
        }
    }

    bool advance() {
        if (!playing_ || atEnd()) return false;
        seek(currentTick_ + 1);
        return true;
    }

    const DungeonGame& game(int player) const { return player_.game(player); }

private:
    static std::size_t computeLength(const Replay& r) {
        std::size_t longest = 0;
        for (const auto& trace : r.traces) {
            if (trace.size() > longest) longest = trace.size();
        }
        return longest;
    }

    Replay replay_;
    ReplayPlayer player_;
    std::size_t totalTicks_ = 0;
    std::size_t currentTick_ = 0;
    bool playing_ = false;
};

} // namespace IKore::game
