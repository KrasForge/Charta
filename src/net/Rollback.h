#pragma once

#include <algorithm>
#include <cstddef>
#include <deque>
#include <functional>
#include <utility>
#include <vector>

namespace IKore::net {

template <class Input>
struct InputSlot {
    Input value{};
    bool present = false;
    bool confirmed = false;
};

template <class State, class Input>
class RollbackSession {
public:
    using StepFn = std::function<void(State&, const std::vector<Input>&, int)>;

    RollbackSession(int numPlayers, int localPlayer, State initial, StepFn step,
                    int maxRollbackFrames = 256)
        : players_(numPlayers),
          local_(localPlayer),
          state_(std::move(initial)),
          step_(std::move(step)),
          maxWindow_(std::max(1, maxRollbackFrames)) {
        snapshots_.push_back(state_);
    }

    int currentFrame() const noexcept { return frame_; }
    const State& state() const noexcept { return state_; }
    int rollbackCount() const noexcept { return rollbacks_; }
    int numPlayers() const noexcept { return players_; }

    void advanceFrame(const Input& localInput) {
        reserveFrame(frame_);
        if (local_ >= 0 && local_ < players_) {
            assignSlot(local_, frame_, localInput, true);
        }
        for (int p = 0; p < players_; ++p) {
            if (p != local_ && !slotAt(p, frame_).present) {
                assignSlot(p, frame_, predictInput(p, frame_), false);
            }
        }
        saveSnapshot(frame_);
        runStep(frame_);
        ++frame_;
        pruneHistory();
    }

    void addRemoteInput(int player, int frame, const Input& input) {
        if (player < 0 || player >= players_ || frame < 0) return;
        reserveFrame(frame);
        auto& entry = slotAt(player, frame);
        const bool mismatch = entry.present && !entry.confirmed && !(entry.value == input);
        entry.value = input;
        entry.present = true;
        entry.confirmed = true;
        if (frame < frame_ && mismatch) resimulateFrom(frame);
    }

    int confirmedFrame() const {
        if (players_ <= 0) return 0;
        for (int f = 0; f < totalFrames_; ++f) {
            for (int p = 0; p < players_; ++p) {
                const auto& entry = slotAt(p, f);
                if (!entry.present || !entry.confirmed) return f;
            }
        }
        return totalFrames_;
    }

    bool snapshotAt(int frame, State& out) const {
        if (frame < baseFrame_) return false;
        const auto offset = static_cast<std::size_t>(frame - baseFrame_);
        if (offset >= snapshots_.size()) return false;
        out = snapshots_[offset];
        return true;
    }

private:
    InputSlot<Input>& slotAt(int player, int frame) {
        return slots_[static_cast<std::size_t>(frame) * static_cast<std::size_t>(players_) +
                      static_cast<std::size_t>(player)];
    }

    const InputSlot<Input>& slotAt(int player, int frame) const {
        return slots_[static_cast<std::size_t>(frame) * static_cast<std::size_t>(players_) +
                      static_cast<std::size_t>(player)];
    }

    void reserveFrame(int frame) {
        if (players_ <= 0 || frame < totalFrames_) return;
        totalFrames_ = frame + 1;
        slots_.resize(static_cast<std::size_t>(totalFrames_) * static_cast<std::size_t>(players_));
    }

    void assignSlot(int player, int frame, const Input& input, bool confirmed) {
        auto& entry = slotAt(player, frame);
        entry.value = input;
        entry.present = true;
        entry.confirmed = confirmed;
    }

    Input predictInput(int player, int frame) const {
        for (int f = std::min(frame - 1, totalFrames_ - 1); f >= 0; --f) {
            const auto& entry = slotAt(player, f);
            if (entry.present) return entry.value;
        }
        return Input{};
    }

    void saveSnapshot(int frame) {
        const auto offset = static_cast<std::size_t>(frame - baseFrame_);
        if (offset < snapshots_.size()) {
            snapshots_[offset] = state_;
        } else {
            snapshots_.push_back(state_);
        }
    }

    void runStep(int frame) {
        std::vector<Input> frameInputs(static_cast<std::size_t>(std::max(0, players_)));
        for (int p = 0; p < players_; ++p) {
            frameInputs[static_cast<std::size_t>(p)] = slotAt(p, frame).value;
        }
        step_(state_, frameInputs, frame);
    }

    void resimulateFrom(int targetFrame) {
        const int start = std::max(targetFrame, baseFrame_);
        const int end = frame_;
        state_ = snapshots_[static_cast<std::size_t>(start - baseFrame_)];
        frame_ = start;
        for (int f = start; f < end; ++f) {
            for (int p = 0; p < players_; ++p) {
                if (p != local_ && !slotAt(p, f).confirmed) {
                    assignSlot(p, f, predictInput(p, f), false);
                }
            }
            snapshots_[static_cast<std::size_t>(f - baseFrame_)] = state_;
            runStep(f);
            ++frame_;
        }
        ++rollbacks_;
    }

    void pruneHistory() {
        const int keepFrom = frame_ - maxWindow_;
        while (baseFrame_ < keepFrom && !snapshots_.empty()) {
            snapshots_.pop_front();
            ++baseFrame_;
        }
    }

    int players_;
    int local_;
    State state_;
    StepFn step_;
    int maxWindow_;
    int frame_ = 0;
    int rollbacks_ = 0;
    int totalFrames_ = 0;
    int baseFrame_ = 0;
    std::vector<InputSlot<Input>> slots_;
    std::deque<State> snapshots_;
};

} // namespace IKore::net
