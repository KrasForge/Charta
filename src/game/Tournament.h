#pragma once

#include "game/Versus.h"

#include <algorithm>
#include <cstddef>
#include <numeric>
#include <vector>

namespace IKore::game {

struct BracketMatch {
    int round = 0;
    int playerA = -1;
    int playerB = -1;
    int winner = -1;
};

class Tournament {
public:
    explicit Tournament(int numPlayers) {
        const int count = std::max(1, numPlayers);
        survivors_.resize(static_cast<std::size_t>(count));
        std::iota(survivors_.begin(), survivors_.end(), 0);
        scheduleRound();
    }

    bool complete() const noexcept { return survivors_.size() <= 1; }
    int champion() const noexcept { return complete() && !survivors_.empty() ? survivors_.front() : -1; }
    int round() const noexcept { return round_; }
    int pendingMatches() const noexcept { return static_cast<int>(pairings_.size()) - cursor_; }

    BracketMatch nextMatch() const {
        if (cursor_ >= static_cast<int>(pairings_.size())) return {};
        return pairings_[static_cast<std::size_t>(cursor_)];
    }

    const std::vector<BracketMatch>& history() const noexcept { return history_; }

    bool reportMatch(const MatchRecord& rec) {
        if (complete() || cursor_ >= static_cast<int>(pairings_.size())) return false;
        VersusResult verified;
        if (!verifyMatch(rec, verified)) return false;

        BracketMatch& slot = pairings_[static_cast<std::size_t>(cursor_)];
        slot.winner = verified.winner == 0 ? slot.playerA : slot.playerB;
        winners_.push_back(slot.winner);
        history_.push_back(slot);
        ++cursor_;

        if (cursor_ == static_cast<int>(pairings_.size())) {
            if (byeSeed_ >= 0) winners_.push_back(byeSeed_);
            survivors_ = std::move(winners_);
            ++round_;
            if (survivors_.size() > 1) scheduleRound();
        }
        return true;
    }

private:
    void scheduleRound() {
        pairings_.clear();
        winners_.clear();
        cursor_ = 0;
        byeSeed_ = -1;
        for (std::size_t i = 0; i + 1 < survivors_.size(); i += 2) {
            pairings_.push_back({round_, survivors_[i], survivors_[i + 1], -1});
        }
        if (survivors_.size() % 2 != 0) byeSeed_ = survivors_.back();
    }

    int round_ = 0;
    std::vector<int> survivors_;
    std::vector<BracketMatch> pairings_;
    std::vector<int> winners_;
    std::vector<BracketMatch> history_;
    int cursor_ = 0;
    int byeSeed_ = -1;
};

} // namespace IKore::game
