#pragma once

#include "game/DungeonGame.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace IKore::game {

namespace detail {

inline void mixQuantizedFloat(std::uint64_t& digest, float val) noexcept {
    constexpr std::uint64_t kPrime = 1099511628211ULL;
    const auto q = static_cast<std::int64_t>(std::llround(static_cast<double>(val) * 1024.0));
    for (int shift = 0; shift < 64; shift += 8) {
        digest ^= static_cast<std::uint64_t>((q >> shift) & 0xFF);
        digest *= kPrime;
    }
}

} // namespace detail

inline std::vector<GameInput> randomInputStream(std::uint64_t seed, int steps) {
    std::vector<GameInput> seq;
    if (steps <= 0) return seq;
    seq.reserve(static_cast<std::size_t>(steps));
    std::uint64_t state = seed * 6364136223846793005ULL + 1442695040888963407ULL;
    const auto drawAxis = [&]() noexcept {
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        const auto pick = static_cast<std::uint32_t>(state >> 32) % 3u;
        return static_cast<float>(static_cast<int>(pick) - 1);
    };
    for (int i = 0; i < steps; ++i) seq.push_back({drawAxis(), drawAxis()});
    return seq;
}

inline std::uint64_t simulateDigest(const DungeonGame& base, std::uint64_t seed, int steps,
                                    float dt = 1.0f / 60.0f) {
    DungeonGame sim = base;
    const auto stream = randomInputStream(seed, steps);
    std::uint64_t hash = 1469598103934665603ULL;
    constexpr std::uint64_t kPrime = 1099511628211ULL;
    for (const auto& cmd : stream) {
        sim.update(cmd, dt);
        detail::mixQuantizedFloat(hash, sim.playerPosition.x);
        detail::mixQuantizedFloat(hash, sim.playerPosition.z);
        hash ^= static_cast<std::uint64_t>(sim.coinsCollected);
        hash *= kPrime;
        hash ^= static_cast<std::uint64_t>(sim.status);
        hash *= kPrime;
    }
    return hash;
}

struct FuzzReport {
    int seedsChecked = 0;
    bool deterministic = true;
};

inline FuzzReport fuzzDeterminism(const DungeonGame& base, std::uint64_t nSeeds, int steps,
                                  float dt = 1.0f / 60.0f) {
    FuzzReport rep;
    for (std::uint64_t seed = 0; seed < nSeeds; ++seed) {
        ++rep.seedsChecked;
        if (simulateDigest(base, seed, steps, dt) != simulateDigest(base, seed, steps, dt)) {
            rep.deterministic = false;
            return rep;
        }
    }
    return rep;
}

using SimDigestFn = std::function<std::uint64_t(std::uint64_t seed, int steps)>;

struct DivergenceReport {
    bool found = false;
    std::uint64_t minimalSeed = 0;
    int minimalSteps = 0;
    int seedsChecked = 0;
};

inline int shrinkSteps(const SimDigestFn& a, const SimDigestFn& b, std::uint64_t seed, int maxSteps) {
    for (int len = 1; len <= maxSteps; ++len) {
        if (a(seed, len) != b(seed, len)) return len;
    }
    return maxSteps;
}

inline DivergenceReport fuzzDivergence(const SimDigestFn& a, const SimDigestFn& b,
                                       std::uint64_t nSeeds, int steps) {
    DivergenceReport rep;
    for (std::uint64_t seed = 0; seed < nSeeds; ++seed) {
        ++rep.seedsChecked;
        if (a(seed, steps) != b(seed, steps)) {
            rep.found = true;
            rep.minimalSeed = seed;
            rep.minimalSteps = shrinkSteps(a, b, seed, steps);
            return rep;
        }
    }
    return rep;
}

} // namespace IKore::game
