#pragma once

#include "game/DoodleScene.h"
#include "game/Solver.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <random>
#include <utility>
#include <vector>

namespace IKore::game {

struct GenParams {
    int gridW = 12;
    int gridH = 9;
    int coins = 3;
    int enemies = 0;
    float wallDensity = 0.15f;
    int minPar = -1;
    int maxPar = -1;
    float cellWorld = 2.0f;
    int maxAttempts = 300;
};

struct GenResult {
    bool ok = false;
    LevelSpec spec;
    SolveResult solve;
    int attempts = 0;
    unsigned seedUsed = 0;
};

namespace detail {

inline LevelSpec assembleGeneratedSpec(int w, int h, float cell, const std::vector<std::uint8_t>& blocked,
                                       int startCell, int goalCell, const std::vector<int>& coinCells,
                                       const std::vector<int>& foeCells) {
    LevelSpec spec;
    spec.wallHeight = 3.0f;
    spec.wallThickness = cell;

    const auto cellMid = [&](int gx, int gz) noexcept {
        return ecs::Vec3{static_cast<float>(gx) * cell, 0.0f, static_cast<float>(gz) * cell};
    };
    const auto pushBlockWall = [&](int gx, int gz) {
        const ecs::Vec3 mid = cellMid(gx, gz);
        spec.walls.push_back(Wall{{{mid.x - cell * 0.5f, 0.0f, mid.z}, {mid.x + cell * 0.5f, 0.0f, mid.z}}});
    };

    for (int x = 0; x <= w + 1; ++x) {
        pushBlockWall(x, 0);
        pushBlockWall(x, h + 1);
    }
    for (int z = 1; z <= h; ++z) {
        pushBlockWall(0, z);
        pushBlockWall(w + 1, z);
    }
    for (int idx = 0; idx < static_cast<int>(blocked.size()); ++idx) {
        if (blocked[static_cast<std::size_t>(idx)]) pushBlockWall(idx % w + 1, idx / w + 1);
    }

    const auto interiorPos = [&](int idx) noexcept { return cellMid(idx % w + 1, idx / w + 1); };
    spec.symbols.push_back({"player", interiorPos(startCell), 0.0f});
    spec.symbols.push_back({"exit", interiorPos(goalCell), 0.0f});
    for (int c : coinCells) spec.symbols.push_back({"coin", interiorPos(c), 0.0f});
    for (int f : foeCells) spec.symbols.push_back({"enemy", interiorPos(f), 0.0f});
    return spec;
}

} // namespace detail

inline GenResult generateLevel(unsigned seed, const GenParams& params = {}) {
    GenResult out;
    out.seedUsed = seed;

    const int w = std::max(2, params.gridW);
    const int h = std::max(2, params.gridH);
    const float cell = params.cellWorld > 1e-4f ? params.cellWorld : 2.0f;
    const int area = w * h;
    const int nCoins = std::max(0, params.coins);
    const int nEnemies = std::max(0, params.enemies);
    const int required = 2 + nCoins + nEnemies;
    const int budget = std::max(1, params.maxAttempts);

    for (int trial = 0; trial < budget; ++trial) {
        std::mt19937 eng(seed ^ (0x9E3779B9u * static_cast<unsigned>(trial + 1)));
        const auto pickInt = [&](int bound) noexcept {
            return bound <= 0 ? 0 : static_cast<int>(eng() % static_cast<unsigned>(bound));
        };

        int wallGoal = static_cast<int>(params.wallDensity * static_cast<float>(area));
        wallGoal = std::min(wallGoal, std::max(0, area - required - 2));
        std::vector<std::uint8_t> blocked(static_cast<std::size_t>(area), 0);
        for (int i = 0; i < wallGoal; ++i) blocked[static_cast<std::size_t>(pickInt(area))] = 1;

        std::vector<int> open;
        open.reserve(static_cast<std::size_t>(area));
        for (int i = 0; i < area; ++i) {
            if (!blocked[static_cast<std::size_t>(i)]) open.push_back(i);
        }
        if (static_cast<int>(open.size()) < required) continue;

        const auto drawOpen = [&]() noexcept {
            const auto pos = static_cast<std::size_t>(pickInt(static_cast<int>(open.size())));
            const int chosen = open[pos];
            open[pos] = open.back();
            open.pop_back();
            return chosen;
        };

        const int startCell = drawOpen();
        const int goalCell = drawOpen();
        std::vector<int> coinCells(static_cast<std::size_t>(nCoins));
        for (int& c : coinCells) c = drawOpen();
        std::vector<int> foeCells(static_cast<std::size_t>(nEnemies));
        for (int& f : foeCells) f = drawOpen();

        LevelSpec spec = detail::assembleGeneratedSpec(w, h, cell, blocked, startCell, goalCell, coinCells, foeCells);
        const SolveResult check = solve(loadGame(convert(spec)));
        if (!check.solvable || check.reachableCoins != nCoins) continue;
        if (params.minPar >= 0 && check.par < params.minPar) continue;
        if (params.maxPar >= 0 && check.par > params.maxPar) continue;

        out.ok = true;
        out.spec = std::move(spec);
        out.solve = check;
        out.attempts = trial + 1;
        return out;
    }

    out.attempts = budget;
    return out;
}

} // namespace IKore::game
