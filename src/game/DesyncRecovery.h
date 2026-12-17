#pragma once

#include "game/DoodleRollback.h"
#include "ui/HudFramework.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace IKore::game {

struct ConnectionQuality {
    int inputDelayFrames = 0;
    int droppedFrames = 0;
    int lateFrames = 0;
    int lastRollbackDepth = 0;
    int resyncs = 0;

    float score() const noexcept {
        const float raw = 1.0f - 0.03f * static_cast<float>(inputDelayFrames) -
                          0.05f * static_cast<float>(droppedFrames) -
                          0.02f * static_cast<float>(lateFrames) -
                          0.02f * static_cast<float>(lastRollbackDepth);
        return std::clamp(raw, 0.0f, 1.0f);
    }

    const char* level() const noexcept {
        const float val = score();
        if (val >= 0.75f) return "good";
        if (val >= 0.4f) return "fair";
        return "poor";
    }
};

inline bool shouldPause(const ConnectionQuality& quality, float threshold = 0.3f) noexcept {
    return quality.score() < threshold;
}

inline bool diverged(const DoodleNetState& lhs, const DoodleNetState& rhs) noexcept {
    return stateDigest(lhs) != stateDigest(rhs);
}

struct ResyncResult {
    bool recovered = false;
    int rollbackDepth = 0;
    std::uint64_t digest = 0;
};

inline ResyncResult resyncFrom(DoodleNetState& local, const DoodleNetState& authoritative,
                               const std::vector<std::vector<GameInput>>& pendingInputs, float dt,
                               ConnectionQuality* quality = nullptr) {
    local = authoritative;
    for (std::size_t idx = 0; idx < pendingInputs.size(); ++idx) {
        doodleStep(local, pendingInputs[idx], static_cast<int>(idx), dt);
    }
    const int depth = static_cast<int>(pendingInputs.size());
    if (quality != nullptr) {
        quality->lastRollbackDepth = depth;
        ++quality->resyncs;
    }
    return {true, depth, stateDigest(local)};
}

inline Hud buildQualityHud(const ConnectionQuality& quality, bool resyncing = false) {
    Hud hud;
    hud.add(hudBar("net_quality", HudAnchor::TopRight, {8.0f, 8.0f}, {120.0f, 10.0f},
                   [&quality]() { return quality.score(); }));
    hud.add(hudValue("net_delay", HudAnchor::TopRight, {8.0f, 24.0f}, {120.0f, 14.0f},
                     [&quality]() { return quality.inputDelayFrames; }));
    hud.add(hudText("net_status", HudAnchor::TopRight, {8.0f, 42.0f}, {120.0f, 14.0f},
                    [&quality, resyncing]() { return std::string(resyncing ? "RESYNC" : quality.level()); }));
    return hud;
}

} // namespace IKore::game
