#pragma once

#include "game/DungeonGame.h"
#include "game/Solver.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <queue>
#include <string>
#include <utility>
#include <vector>

namespace IKore::game {

struct RepairEdit {
    std::string what;
    ecs::Vec3 from{};
    ecs::Vec3 to{};
};

struct RepairOptions {
    SolveOptions solve{};
    bool apply = true;
};

struct RepairResult {
    bool wasSolvable = false;
    bool nowSolvable = false;
    std::vector<RepairEdit> edits;
    DungeonGame level;
};

namespace detail {

inline float xzDistSq(const ecs::Vec3& a, const ecs::Vec3& b) noexcept {
    const float dx = a.x - b.x;
    const float dz = a.z - b.z;
    return dx * dx + dz * dz;
}

inline std::vector<ecs::Vec3> floodReachableCells(const DungeonGame& game, const SolveOptions& opt) {
    const SolverGrid gl = buildGrid(game, opt);
    const int total = gl.nx * gl.nz;
    std::vector<ecs::Vec3> centers;
    if (total <= 0) return centers;

    std::vector<std::uint8_t> open(static_cast<std::size_t>(total), 0);
    for (int id = 0; id < total; ++id) {
        if (!game.hitsWall(gl.center(id), game.playerRadius)) open[static_cast<std::size_t>(id)] = 1;
    }
    const int origin = gl.cellOf(game.playerPosition.x, game.playerPosition.z);
    if (origin < 0 || !open[static_cast<std::size_t>(origin)]) return centers;

    std::vector<std::uint8_t> visited(static_cast<std::size_t>(total), 0);
    std::queue<int> frontier;
    visited[static_cast<std::size_t>(origin)] = 1;
    frontier.push(origin);

    constexpr int kStepX[4] = {1, -1, 0, 0};
    constexpr int kStepZ[4] = {0, 0, 1, -1};
    while (!frontier.empty()) {
        const int cur = frontier.front();
        frontier.pop();
        centers.push_back(gl.center(cur));
        const int gx = cur % gl.nx;
        const int gz = cur / gl.nx;
        for (int d = 0; d < 4; ++d) {
            const int nb = gl.index(gx + kStepX[d], gz + kStepZ[d]);
            if (nb < 0) continue;
            const auto uNb = static_cast<std::size_t>(nb);
            if (visited[uNb] || !open[uNb]) continue;
            visited[uNb] = 1;
            frontier.push(nb);
        }
    }
    return centers;
}

inline ecs::Vec3 closestCenter(const std::vector<ecs::Vec3>& pool, const ecs::Vec3& target) noexcept {
    ecs::Vec3 best = pool.front();
    float bestD2 = std::numeric_limits<float>::max();
    for (const auto& pt : pool) {
        const float d2 = xzDistSq(pt, target);
        if (d2 < bestD2) {
            bestD2 = d2;
            best = pt;
        }
    }
    return best;
}

} // namespace detail

inline RepairResult repairLevel(const DungeonGame& base, const RepairOptions& opt = {}) {
    RepairResult res;
    res.level = base;
    const SolveResult initial = solve(base, opt.solve);
    if (initial.solvable) {
        res.wasSolvable = true;
        res.nowSolvable = true;
        return res;
    }

    const auto reachable = detail::floodReachableCells(base, opt.solve);
    if (reachable.empty()) return res;

    DungeonGame repaired = base;
    if (repaired.hasExit && !initial.exitReachable) {
        const ecs::Vec3 dst = detail::closestCenter(reachable, repaired.exitPosition);
        res.edits.push_back({"exit", repaired.exitPosition, dst});
        repaired.exitPosition = dst;
    }

    const float pickupR2 = (base.playerRadius + base.coinRadius) * (base.playerRadius + base.coinRadius);
    for (auto& coin : repaired.coins) {
        bool hit = false;
        for (const auto& cell : reachable) {
            if (detail::xzDistSq(cell, coin.position) <= pickupR2) {
                hit = true;
                break;
            }
        }
        if (!hit) {
            const ecs::Vec3 dst = detail::closestCenter(reachable, coin.position);
            res.edits.push_back({"coin", coin.position, dst});
            coin.position = dst;
        }
    }

    res.nowSolvable = solve(repaired, opt.solve).solvable;
    if (opt.apply) res.level = std::move(repaired);
    return res;
}

} // namespace IKore::game
