#pragma once

#include "core/sim/Simulation.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <utility>

namespace IKore::sim {

template <typename State>
class Timeline {
public:
    explicit Timeline(State initial, std::uint64_t seed = 0, double fixedDelta = 1.0 / 60.0,
                      std::size_t historyCapacity = 256, int maxStepsPerFrame = 8)
        : current_(std::move(initial)),
          rng_(seed),
          clock_{fixedDelta, 0.0, maxStepsPerFrame},
          maxHistory_(std::max<std::size_t>(1, historyCapacity)) {
        frames_.push_back(Frame{tick_, rng_.state(), current_});
    }

    void pause() { paused_ = true; }
    void resume() { paused_ = false; }
    bool paused() const { return paused_; }

    void setTimeScale(double rate) { rate_ = rate < 0.0 ? 0.0 : rate; }
    double timeScale() const { return rate_; }

    void requestStep(int count = 1) {
        if (count > 0) queuedSteps_ += count;
    }

    template <typename StepFn>
    int advance(double realDt, StepFn&& onStep) {
        int executed = 0;
        while (queuedSteps_ > 0) {
            stepOnce(onStep);
            --queuedSteps_;
            ++executed;
        }
        if (!paused_) {
            const int count = clock_.stepsFor(realDt * rate_);
            for (int i = 0; i < count; ++i) {
                stepOnce(onStep);
                ++executed;
            }
        }
        return executed;
    }

    std::uint64_t tick() const { return tick_; }
    std::uint64_t oldestTick() const { return frames_.front().tick; }
    std::size_t historySize() const { return frames_.size(); }

    bool canRewindTo(std::uint64_t target) const {
        return target >= frames_.front().tick && target <= tick_;
    }

    bool rewindTo(std::uint64_t target) {
        if (!canRewindTo(target)) return false;
        while (frames_.back().tick > target) frames_.pop_back();
        const Frame& f = frames_.back();
        current_ = f.state;
        rng_.setState(f.rngState);
        tick_ = f.tick;
        clock_.accumulator = 0.0;
        return true;
    }

    const State& state() const { return current_; }
    DeterministicRng& rng() { return rng_; }
    double fixedDelta() const { return clock_.fixedDelta; }
    double alpha() const { return clock_.alpha(); }

private:
    struct Frame {
        std::uint64_t tick;
        std::uint64_t rngState;
        State state;
    };

    template <typename StepFn>
    void stepOnce(StepFn&& onStep) {
        onStep(current_, tick_, rng_);
        ++tick_;
        frames_.push_back(Frame{tick_, rng_.state(), current_});
        while (frames_.size() > maxHistory_) frames_.pop_front();
    }

    State current_;
    DeterministicRng rng_;
    FixedTimestep clock_;
    std::deque<Frame> frames_;
    std::size_t maxHistory_ = 1;
    std::uint64_t tick_ = 0;
    int queuedSteps_ = 0;
    double rate_ = 1.0;
    bool paused_ = false;
};

} // namespace IKore::sim
