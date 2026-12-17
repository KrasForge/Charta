#pragma once

#include "game/DungeonGame.h"
#include "game/LevelFormat.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <queue>
#include <string>
#include <utility>
#include <vector>

namespace IKore::game {

struct SolveOptions {
    float cellSize = 0.5f;
    int padCells = 2;
    bool enemiesAsHazard = false;
    int maxCoinsExact = 16;
};

struct SolveResult {
    bool solvable = false;
    int par = -1;
    int totalCoins = 0;
    int reachableCoins = 0;
    bool exitReachable = false;
    int unreachableObjectives = 0;
    std::vector<ecs::Vec3> path;
};

namespace detail {

struct GridLayout {
    float minX = 0.0f;
    float minZ = 0.0f;
    float step = 0.5f;
    int cols = 0;
    int rows = 0;

    int toIndex(int gx, int gz) const noexcept {
        return (gx >= 0 && gz >= 0 && gx < cols && gz < rows) ? gz * cols + gx : -1;
    }

    int cellAt(float x, float z) const noexcept {
        return toIndex(static_cast<int>(std::floor((x - minX) / step)),
                       static_cast<int>(std::floor((z - minZ) / step)));
    }

    ecs::Vec3 cellPos(int id) const noexcept {
        return {minX + (static_cast<float>(id % cols) + 0.5f) * step, 0.0f,
                minZ + (static_cast<float>(id / cols) + 0.5f) * step};
    }
};

inline GridLayout makeSolverGrid(const DungeonGame& g, const SolveOptions& opt) {
    float loX = g.playerPosition.x, hiX = g.playerPosition.x;
    float loZ = g.playerPosition.z, hiZ = g.playerPosition.z;
    const auto include = [&](const ecs::Vec3& p, float pad) {
        loX = std::min(loX, p.x - pad);
        hiX = std::max(hiX, p.x + pad);
        loZ = std::min(loZ, p.z - pad);
        hiZ = std::max(hiZ, p.z + pad);
    };
    for (const auto& w : g.walls) include(w.center, 0.5f * std::max(std::fabs(w.size.x), std::fabs(w.size.z)));
    for (const auto& c : g.coins) include(c.position, 0.0f);
    for (const auto& e : g.enemies) include(e.position, 0.0f);
    for (const auto& b : g.blocks) include(b.position, 0.5f * g.blockGrid);
    if (g.hasExit) include(g.exitPosition, 0.0f);

    GridLayout gl;
    gl.step = opt.cellSize > 1e-4f ? opt.cellSize : 0.5f;
    gl.minX = loX - static_cast<float>(opt.padCells) * gl.step;
    gl.minZ = loZ - static_cast<float>(opt.padCells) * gl.step;
    gl.cols = std::max(1, static_cast<int>(std::ceil((hiX - loX) / gl.step)) + 2 * opt.padCells + 1);
    gl.rows = std::max(1, static_cast<int>(std::ceil((hiZ - loZ) / gl.step)) + 2 * opt.padCells + 1);
    return gl;
}

struct SolverGrid {
    float minX = 0.0f;
    float minZ = 0.0f;
    float cellSize = 0.5f;
    int nx = 0;
    int nz = 0;

    int index(int gx, int gz) const noexcept {
        return (gx >= 0 && gz >= 0 && gx < nx && gz < nz) ? gz * nx + gx : -1;
    }

    int cellOf(float x, float z) const noexcept {
        return index(static_cast<int>(std::floor((x - minX) / cellSize)),
                     static_cast<int>(std::floor((z - minZ) / cellSize)));
    }

    ecs::Vec3 center(int id) const noexcept {
        return {minX + (static_cast<float>(id % nx) + 0.5f) * cellSize, 0.0f,
                minZ + (static_cast<float>(id / nx) + 0.5f) * cellSize};
    }
};

inline SolverGrid buildGrid(const DungeonGame& g, const SolveOptions& opt) {
    const GridLayout gl = makeSolverGrid(g, opt);
    return {gl.minX, gl.minZ, gl.step, gl.cols, gl.rows};
}

} // namespace detail

struct SolverGridSize {
    int nx = 0;
    int nz = 0;
};

inline SolverGridSize solverGridSize(const DungeonGame& g, const SolveOptions& opt = {}) {
    const detail::GridLayout gl = detail::makeSolverGrid(g, opt);
    return {gl.cols, gl.rows};
}

namespace detail {

inline void tagObjectives(const DungeonGame& g, const GridLayout& gl, const std::vector<std::uint8_t>& open,
                          std::vector<std::uint32_t>& coinMask, std::vector<std::uint8_t>& exitCell) {
    const int nCells = gl.cols * gl.rows;
    const int nCoins = static_cast<int>(g.coins.size());
    const float coinR2 = (g.playerRadius + g.coinRadius) * (g.playerRadius + g.coinRadius);
    const float exitR2 = (g.playerRadius + g.exitRadius) * (g.playerRadius + g.exitRadius);
    coinMask.assign(static_cast<std::size_t>(nCells), 0u);
    exitCell.assign(static_cast<std::size_t>(nCells), 0u);

    for (int id = 0; id < nCells; ++id) {
        if (!open[id]) continue;
        const ecs::Vec3 p = gl.cellPos(id);
        for (int k = 0; k < nCoins; ++k) {
            const float dx = p.x - g.coins[k].position.x;
            const float dz = p.z - g.coins[k].position.z;
            if (dx * dx + dz * dz <= coinR2) coinMask[id] |= (1u << k);
        }
        if (g.hasExit) {
            const float dx = p.x - g.exitPosition.x;
            const float dz = p.z - g.exitPosition.z;
            if (dx * dx + dz * dz <= exitR2) exitCell[id] = 1;
        }
    }
}

inline bool tryBlockStep(const GridLayout& gl, const std::vector<std::uint8_t>& open, int cell,
                         const std::vector<int>& blocks, int dx, int dz, int& nextCell,
                         std::vector<int>& nextBlocks) {
    const int gx = cell % gl.cols;
    const int gz = cell / gl.cols;
    nextCell = gl.toIndex(gx + dx, gz + dz);
    if (nextCell < 0 || !open[nextCell]) return false;

    nextBlocks = blocks;
    auto it = std::find(nextBlocks.begin(), nextBlocks.end(), nextCell);
    if (it != nextBlocks.end()) {
        const int beyond = gl.toIndex(gx + 2 * dx, gz + 2 * dz);
        if (beyond < 0 || !open[beyond]) return false;
        if (std::find(blocks.begin(), blocks.end(), beyond) != blocks.end()) return false;
        *it = beyond;
        std::sort(nextBlocks.begin(), nextBlocks.end());
    }
    return true;
}

inline int popcountMask(std::uint32_t mask, int limit) noexcept {
    int count = 0;
    for (int k = 0; k < limit; ++k) {
        if (mask & (1u << k)) ++count;
    }
    return count;
}

} // namespace detail

inline SolveResult solveWithBlocks(const DungeonGame& game, const SolveOptions& opt) {
    SolveResult out;
    const int nCoins = static_cast<int>(game.coins.size());
    out.totalCoins = nCoins;

    SolveOptions bOpt = opt;
    bOpt.cellSize = game.blockGrid > 1e-4f ? game.blockGrid : 1.0f;
    const detail::GridLayout gl = detail::makeSolverGrid(game, bOpt);
    const int nCells = gl.cols * gl.rows;
    if (nCells <= 0) return out;

    DungeonGame noBlocks = game;
    noBlocks.blocks.clear();
    std::vector<std::uint8_t> open(static_cast<std::size_t>(nCells), 0);
    for (int id = 0; id < nCells; ++id) {
        if (!noBlocks.blocked(gl.cellPos(id), game.playerRadius)) open[id] = 1;
    }

    std::vector<std::uint32_t> coinMask;
    std::vector<std::uint8_t> exitCell;
    detail::tagObjectives(game, gl, open, coinMask, exitCell);

    const int start = gl.cellAt(game.playerPosition.x, game.playerPosition.z);
    if (start < 0 || !open[start]) return out;

    std::vector<int> initBlocks;
    initBlocks.reserve(game.blocks.size());
    for (const auto& blk : game.blocks) {
        const int bc = gl.cellAt(blk.position.x, blk.position.z);
        if (bc < 0) return out;
        initBlocks.push_back(bc);
    }
    std::sort(initBlocks.begin(), initBlocks.end());

    if (nCoins > opt.maxCoinsExact) return out;
    const std::uint32_t allCoins = nCoins >= 32 ? 0xFFFFFFFFu : ((1u << nCoins) - 1u);
    constexpr int kDx[4] = {1, -1, 0, 0};
    constexpr int kDz[4] = {0, 0, 1, -1};
    constexpr std::size_t kMaxStates = 4000000;

    const auto packKey = [](int cell, std::uint32_t mask, const std::vector<int>& blks) {
        std::vector<int> key;
        key.reserve(blks.size() + 2);
        key.push_back(cell);
        key.push_back(static_cast<int>(mask));
        key.insert(key.end(), blks.begin(), blks.end());
        return key;
    };

    std::map<std::vector<int>, int> dist;
    std::map<std::vector<int>, std::vector<int>> prev;
    std::queue<std::vector<int>> q;
    const auto initKey = packKey(start, coinMask[start], initBlocks);
    dist[initKey] = 0;
    q.push(initKey);

    std::vector<int> goalKey;
    bool solved = false;
    while (!q.empty()) {
        const auto cur = q.front();
        q.pop();
        const int cell = cur[0];
        const auto mask = static_cast<std::uint32_t>(cur[1]);
        if (mask == allCoins && exitCell[cell]) {
            goalKey = cur;
            solved = true;
            break;
        }
        const int dCur = dist[cur];
        const std::vector<int> curBlks(cur.begin() + 2, cur.end());
        for (int d = 0; d < 4; ++d) {
            int nextCell = -1;
            std::vector<int> nextBlks;
            if (!detail::tryBlockStep(gl, open, cell, curBlks, kDx[d], kDz[d], nextCell, nextBlks)) {
                continue;
            }
            const auto nextKey = packKey(nextCell, mask | coinMask[nextCell], nextBlks);
            if (dist.count(nextKey)) continue;
            dist[nextKey] = dCur + 1;
            prev[nextKey] = cur;
            q.push(nextKey);
        }
        if (dist.size() > kMaxStates) break;
    }

    if (solved) {
        out.solvable = true;
        out.par = dist[goalKey];
        out.reachableCoins = nCoins;
        out.exitReachable = true;
        out.unreachableObjectives = 0;
        std::vector<int> trace;
        for (auto s = goalKey;;) {
            trace.push_back(s[0]);
            const auto it = prev.find(s);
            if (it == prev.end()) break;
            s = it->second;
        }
        std::reverse(trace.begin(), trace.end());
        out.path.reserve(trace.size());
        for (int c : trace) out.path.push_back(gl.cellPos(c));
        return out;
    }

    const auto reachKey = [](int cell, const std::vector<int>& blks) {
        std::vector<int> key;
        key.reserve(blks.size() + 1);
        key.push_back(cell);
        key.insert(key.end(), blks.begin(), blks.end());
        return key;
    };
    std::map<std::vector<int>, std::uint8_t> seen;
    std::queue<std::pair<int, std::vector<int>>> rq;
    seen[reachKey(start, initBlocks)] = 1;
    rq.emplace(start, initBlocks);
    std::uint32_t foundCoins = coinMask[start];
    bool foundExit = exitCell[start] != 0;

    while (!rq.empty()) {
        const auto [cell, curBlks] = rq.front();
        rq.pop();
        for (int d = 0; d < 4; ++d) {
            int nextCell = -1;
            std::vector<int> nextBlks;
            if (!detail::tryBlockStep(gl, open, cell, curBlks, kDx[d], kDz[d], nextCell, nextBlks)) {
                continue;
            }
            const auto rk = reachKey(nextCell, nextBlks);
            if (seen.count(rk)) continue;
            seen[rk] = 1;
            foundCoins |= coinMask[nextCell];
            if (exitCell[nextCell]) foundExit = true;
            rq.emplace(nextCell, std::move(nextBlks));
        }
        if (seen.size() > kMaxStates) break;
    }

    out.reachableCoins = detail::popcountMask(foundCoins, nCoins);
    out.exitReachable = foundExit;
    out.unreachableObjectives = (nCoins - out.reachableCoins) + (foundExit ? 0 : 1);
    return out;
}

inline SolveResult solve(const DungeonGame& game, const SolveOptions& opt = {}) {
    if (!game.blocks.empty()) return solveWithBlocks(game, opt);

    SolveResult out;
    const int nCoins = static_cast<int>(game.coins.size());
    out.totalCoins = nCoins;

    const detail::GridLayout gl = detail::makeSolverGrid(game, opt);
    const int nCells = gl.cols * gl.rows;
    if (nCells <= 0) return out;

    const float hazardR2 = (game.playerRadius + game.enemyRadius) * (game.playerRadius + game.enemyRadius);
    std::vector<std::uint8_t> open(static_cast<std::size_t>(nCells), 0);
    for (int id = 0; id < nCells; ++id) {
        const ecs::Vec3 p = gl.cellPos(id);
        bool passable = !game.hitsWall(p, game.playerRadius);
        if (passable && opt.enemiesAsHazard) {
            for (const auto& e : game.enemies) {
                const float dx = p.x - e.position.x;
                const float dz = p.z - e.position.z;
                if (dx * dx + dz * dz <= hazardR2) {
                    passable = false;
                    break;
                }
            }
        }
        open[id] = passable ? 1 : 0;
    }

    std::vector<std::uint32_t> coinMask;
    std::vector<std::uint8_t> exitCell;
    detail::tagObjectives(game, gl, open, coinMask, exitCell);

    const int start = gl.cellAt(game.playerPosition.x, game.playerPosition.z);
    if (start < 0 || !open[start]) return out;

    constexpr int kDx[4] = {1, -1, 0, 0};
    constexpr int kDz[4] = {0, 0, 1, -1};

    {
        std::vector<std::uint8_t> visited(static_cast<std::size_t>(nCells), 0);
        std::queue<int> fq;
        visited[start] = 1;
        fq.push(start);
        std::uint32_t reachMask = 0;
        bool reachExit = false;
        while (!fq.empty()) {
            const int cur = fq.front();
            fq.pop();
            reachMask |= coinMask[cur];
            if (exitCell[cur]) reachExit = true;
            const int gx = cur % gl.cols;
            const int gz = cur / gl.cols;
            for (int d = 0; d < 4; ++d) {
                const int nb = gl.toIndex(gx + kDx[d], gz + kDz[d]);
                if (nb < 0 || visited[nb] || !open[nb]) continue;
                visited[nb] = 1;
                fq.push(nb);
            }
        }
        out.reachableCoins = detail::popcountMask(reachMask, nCoins);
        out.exitReachable = reachExit;
        out.unreachableObjectives = (nCoins - out.reachableCoins) + (reachExit ? 0 : 1);
    }

    if (nCoins > opt.maxCoinsExact) return out;

    const std::uint32_t allCoins = nCoins >= 32 ? 0xFFFFFFFFu : ((1u << nCoins) - 1u);
    const std::size_t maskSpan = static_cast<std::size_t>(allCoins) + 1;
    const std::size_t totalStates = static_cast<std::size_t>(nCells) * maskSpan;

    std::vector<int> dist(totalStates, -1);
    std::vector<int> prev(totalStates, -1);
    const std::size_t s0 = static_cast<std::size_t>(start) * maskSpan + coinMask[start];
    dist[s0] = 0;
    std::queue<std::size_t> q;
    q.push(s0);

    constexpr std::size_t kNone = ~std::size_t{0};
    std::size_t goalState = kNone;
    while (!q.empty()) {
        const std::size_t cur = q.front();
        q.pop();
        const int cell = static_cast<int>(cur / maskSpan);
        const auto mask = static_cast<std::uint32_t>(cur % maskSpan);
        if (mask == allCoins && exitCell[cell]) {
            goalState = cur;
            break;
        }
        const int gx = cell % gl.cols;
        const int gz = cell / gl.cols;
        for (int d = 0; d < 4; ++d) {
            const int nb = gl.toIndex(gx + kDx[d], gz + kDz[d]);
            if (nb < 0 || !open[nb]) continue;
            const std::size_t nxt = static_cast<std::size_t>(nb) * maskSpan + (mask | coinMask[nb]);
            if (dist[nxt] >= 0) continue;
            dist[nxt] = dist[cur] + 1;
            prev[nxt] = static_cast<int>(cur);
            q.push(nxt);
        }
    }

    if (goalState == kNone) return out;
    out.solvable = true;
    out.par = dist[goalState];

    std::vector<int> trace;
    for (int st = static_cast<int>(goalState); st >= 0; st = prev[st]) {
        trace.push_back(static_cast<int>(static_cast<std::size_t>(st) / maskSpan));
    }
    std::reverse(trace.begin(), trace.end());
    out.path.reserve(trace.size());
    for (int c : trace) out.path.push_back(gl.cellPos(c));
    return out;
}

inline SolveResult validateLevel(const SceneDescription& scene, const SolveOptions& opt = {}) {
    return solve(loadGame(scene), opt);
}

inline SolveResult validateLevelJson(const std::string& json, const SolveOptions& opt = {}) {
    LevelSpec spec;
    if (!fromLevelJson(json, spec)) return {};
    return solve(loadGame(convert(spec)), opt);
}

} // namespace IKore::game
