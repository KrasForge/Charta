#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace IKore::audio {

struct CrossfadeGains {
    float fromGain = 0.0f;
    float toGain = 1.0f;
};

class Crossfade {
public:
    explicit Crossfade(float durationSeconds = 0.5f, bool equalPower = true)
        : duration_(std::max(0.0f, durationSeconds)), equalPower_(equalPower) {}

    void reset(float durationSeconds) {
        duration_ = std::max(0.0f, durationSeconds);
        elapsed_ = 0.0f;
    }

    void advance(float dt) {
        if (dt > 0.0f) {
            elapsed_ = std::min(duration_, elapsed_ + dt);
        }
    }

    float progress() const {
        return duration_ > 0.0f ? (elapsed_ / duration_) : 1.0f;
    }

    bool done() const { return progress() >= 1.0f; }

    CrossfadeGains gains() const {
        const float t = progress();
        if (!equalPower_) return {1.0f - t, t};
        constexpr float kHalfPi = 1.57079632679489661923f;
        const float angle = t * kHalfPi;
        return {std::cos(angle), std::sin(angle)};
    }

private:
    float duration_ = 0.0f;
    float elapsed_ = 0.0f;
    bool equalPower_ = true;
};

struct StreamStep {
    int unqueued = 0;
    int requeued = 0;
    bool endOfStream = false;
};

class StreamQueue {
public:
    explicit StreamQueue(int bufferCount) : capacity_(std::max(1, bufferCount)) {}

    template <class PullFn>
    int prime(PullFn&& pull) {
        queued_ = 0;
        ended_ = false;
        streamedFrames_ = 0;
        for (int slot = 0; slot < capacity_; ++slot) {
            const auto pulled = static_cast<long long>(pull());
            if (pulled <= 0) {
                ended_ = true;
                break;
            }
            ++queued_;
            streamedFrames_ += pulled;
        }
        return queued_;
    }

    template <class PullFn>
    StreamStep update(int processedCount, PullFn&& pull) {
        StreamStep step;
        const int completed = std::clamp(processedCount, 0, queued_);
        for (int idx = 0; idx < completed; ++idx) {
            --queued_;
            ++step.unqueued;
            if (ended_) continue;
            const auto pulled = static_cast<long long>(pull());
            if (pulled > 0) {
                ++queued_;
                ++step.requeued;
                streamedFrames_ += pulled;
            } else {
                ended_ = true;
            }
        }
        step.endOfStream = ended_;
        return step;
    }

    int bufferCount() const { return capacity_; }
    int queuedCount() const { return queued_; }
    bool finished() const { return ended_ && queued_ == 0; }
    long long framesStreamed() const { return streamedFrames_; }

private:
    int capacity_ = 1;
    int queued_ = 0;
    bool ended_ = false;
    long long streamedFrames_ = 0;
};

} // namespace IKore::audio
