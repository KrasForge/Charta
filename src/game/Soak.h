#pragma once

#include "game/DungeonGame.h"
#include "game/LevelEditor.h"
#include "game/LevelShare.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>

namespace IKore::game {

struct SoakConfig {
    int iterations = 200;
    int stepsPerSession = 240;
    std::size_t recentCap = 16;
    std::uint64_t seed = 1;
};

struct SoakStats {
    int iterations = 0;
    int gamesPlayed = 0;
    int editsApplied = 0;
    int sharesRoundTripped = 0;
    std::size_t recentCodes = 0;
    bool allShareRoundTripsOk = true;
};

namespace detail {

struct SoakLcg {
    std::uint64_t state;
    explicit SoakLcg(std::uint64_t seed) noexcept
        : state(seed * 2862933555777941757ULL + 3037000493ULL) {}

    std::uint32_t next() noexcept {
        state = state * 2862933555777941757ULL + 3037000493ULL;
        return static_cast<std::uint32_t>(state >> 32);
    }

    int range(int lo, int hi) noexcept {
        return lo + static_cast<int>(next() % static_cast<std::uint32_t>(hi - lo + 1));
    }

    float axis() noexcept { return static_cast<float>(range(-1, 1)); }
};

inline DungeonGame makeSoakArena() {
    SceneDescription desc;
    desc.wallBoxes = {
        {{0.0f, 0.0f, 5.0f}, {10.0f, 3.0f, 0.4f}, 0.0f},
        {{0.0f, 0.0f, -5.0f}, {10.0f, 3.0f, 0.4f}, 0.0f},
        {{5.0f, 0.0f, 0.0f}, {0.4f, 3.0f, 10.0f}, 0.0f},
        {{-5.0f, 0.0f, 0.0f}, {0.4f, 3.0f, 10.0f}, 0.0f},
    };
    desc.spawns = {
        {"player", {0.0f, 0.0f, 0.0f}, 0.0f},
        {"coin", {2.0f, 2.0f, 0.0f}, 0.0f},
        {"exit", {3.0f, -3.0f, 0.0f}, 0.0f},
    };
    return loadGame(desc);
}

} // namespace detail

using SoakRng = detail::SoakLcg;

inline SoakStats runSoak(const SoakConfig& cfg) {
    SoakStats stats;
    const DungeonGame arena = detail::makeSoakArena();
    std::deque<std::string> cache;
    detail::SoakLcg rng(cfg.seed);

    for (int iter = 0; iter < cfg.iterations; ++iter) {
        DungeonGame sim = arena;
        for (int step = 0; step < cfg.stepsPerSession; ++step) {
            sim.update({rng.axis(), rng.axis()}, 1.0f / 60.0f);
        }
        ++stats.gamesPlayed;

        LevelEditor ed;
        ed.placeObject(0, 0, "player");
        ed.placeObject(4, 0, "exit");
        const int nWalls = rng.range(3, 8);
        for (int i = 0; i < nWalls; ++i) {
            ed.placeWall(rng.range(-3, 3), rng.range(-3, 3));
            ++stats.editsApplied;
        }
        ed.placeObject(rng.range(-3, 3), rng.range(-3, 3), "coin");
        ed.undo();
        ed.redo();
        ed.undo();
        ed.eraseWall(rng.range(-3, 3), rng.range(-3, 3));

        const std::string saved = ed.serialize();
        const std::string shared = encodeShare(saved);
        const ShareImport decoded = decodeShare(shared);
        if (!decoded.ok || decoded.levelJson != saved) stats.allShareRoundTripsOk = false;
        ++stats.sharesRoundTripped;

        cache.push_back(shared);
        while (cache.size() > cfg.recentCap) cache.pop_front();
        ++stats.iterations;
    }

    stats.recentCodes = cache.size();
    return stats;
}

} // namespace IKore::game
