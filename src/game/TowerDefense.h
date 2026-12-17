#pragma once

#include "cv/Topology.h"
#include "game/DoodleScene.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <queue>
#include <string>
#include <utility>
#include <vector>

namespace IKore::game {

struct TdRng {
    std::uint64_t state = 0;

    explicit TdRng(std::uint64_t seed = 0) noexcept : state(seed) {}

    std::uint64_t next() noexcept {
        state += 0x9E3779B97F4A7C15ULL;
        std::uint64_t x = state;
        x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
        x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
        return x ^ (x >> 31);
    }

    float unit() noexcept { return static_cast<float>(next() >> 40) * (1.0f / 16777216.0f); }
};

struct TdWave {
    int count = 5;
    float interval = 1.0f;
    float enemyHp = 20.0f;
    float enemySpeed = 2.0f;
    float bounty = 5.0f;
};

struct TdConfig {
    float gridSize = 10.0f;
    int gridPad = 1;
    int startingLives = 10;
    float startingCurrency = 0.0f;
    float towerRange = 20.0f;
    float towerDps = 10.0f;
    float hpJitter = 0.0f;
    std::uint64_t seed = 0;
    std::vector<TdWave> waves;
};

struct TdEnemy {
    ecs::Vec3 position{};
    float hp = 0.0f;
    float maxHp = 0.0f;
    float speed = 0.0f;
    float bounty = 0.0f;
    int waypoint = 1;
    bool alive = true;
    bool reachedGoal = false;
};

struct TdTower {
    ecs::Vec3 position{};
    float range = 0.0f;
    float dps = 0.0f;
};

enum class TdStatus { Playing, Won, Lost };

struct TowerDefense {
    bool valid = false;
    std::vector<int> roomPath;
    std::vector<ecs::Vec3> path;
    std::vector<TdTower> towers;

    TdConfig config;
    TdRng rng{0};
    std::vector<TdEnemy> enemies;
    int lives = 0;
    float currency = 0.0f;
    TdStatus status = TdStatus::Playing;
    std::size_t waveIndex = 0;
    int spawnedInWave = 0;
    float spawnTimer = 0.0f;
    float elapsed = 0.0f;
    int enemiesKilled = 0;
    int enemiesLeaked = 0;

    bool won() const noexcept { return status == TdStatus::Won; }
    bool lost() const noexcept { return status == TdStatus::Lost; }
    bool finished() const noexcept { return status != TdStatus::Playing; }

    int aliveEnemies() const noexcept {
        return static_cast<int>(std::count_if(enemies.begin(), enemies.end(),
                                              [](const TdEnemy& e) { return e.alive; }));
    }

    void update(float dt) {
        if (status != TdStatus::Playing || !valid) return;
        elapsed += dt;

        if (waveIndex < config.waves.size()) {
            const auto& wave = config.waves[waveIndex];
            spawnTimer -= dt;
            while (spawnedInWave < wave.count && spawnTimer <= 0.0f) {
                emitEnemy(wave);
                ++spawnedInWave;
                spawnTimer += wave.interval;
            }
            if (spawnedInWave >= wave.count && aliveEnemies() == 0) {
                ++waveIndex;
                spawnedInWave = 0;
                spawnTimer = 0.0f;
            }
        }

        for (auto& foe : enemies) {
            if (!foe.alive) continue;
            stepAlongPath(foe, dt);
            if (foe.reachedGoal) {
                foe.alive = false;
                ++enemiesLeaked;
                if (--lives <= 0) {
                    lives = 0;
                    status = TdStatus::Lost;
                    return;
                }
            }
        }

        for (const auto& tower : towers) {
            TdEnemy* victim = acquireTarget(tower);
            if (!victim) continue;
            victim->hp -= tower.dps * dt;
            if (victim->hp <= 0.0f) {
                victim->alive = false;
                currency += victim->bounty;
                ++enemiesKilled;
            }
        }

        if (waveIndex >= config.waves.size() && aliveEnemies() == 0 && lives > 0) {
            status = TdStatus::Won;
        }
    }

private:
    void emitEnemy(const TdWave& wave) {
        float hp = wave.enemyHp;
        if (config.hpJitter > 0.0f) {
            hp *= 1.0f + config.hpJitter * (rng.unit() * 2.0f - 1.0f);
        }
        enemies.push_back({path.front(), hp, hp, wave.enemySpeed, wave.bounty, 1, true, false});
    }

    void stepAlongPath(TdEnemy& foe, float dt) const noexcept {
        float travel = foe.speed * dt;
        const int nPts = static_cast<int>(path.size());
        while (travel > 0.0f && foe.waypoint < nPts) {
            const ecs::Vec3& dst = path[static_cast<std::size_t>(foe.waypoint)];
            const float dx = dst.x - foe.position.x;
            const float dz = dst.z - foe.position.z;
            const float len = std::sqrt(dx * dx + dz * dz);
            if (len <= travel) {
                foe.position = dst;
                travel -= len;
                if (++foe.waypoint >= nPts) {
                    foe.reachedGoal = true;
                    return;
                }
            } else {
                foe.position.x += (dx / len) * travel;
                foe.position.z += (dz / len) * travel;
                travel = 0.0f;
            }
        }
    }

    TdEnemy* acquireTarget(const TdTower& tower) noexcept {
        TdEnemy* chosen = nullptr;
        float bestDist = tower.range;
        for (auto& foe : enemies) {
            if (!foe.alive) continue;
            const float dx = foe.position.x - tower.position.x;
            const float dz = foe.position.z - tower.position.z;
            const float dist = std::sqrt(dx * dx + dz * dz);
            if (dist <= bestDist) {
                bestDist = dist;
                chosen = &foe;
            }
        }
        return chosen;
    }
};

namespace detail {

inline std::vector<int> shortestRoomChain(const cv::Topology& topo, int src, int dst) {
    const int n = static_cast<int>(topo.rooms.size());
    if (src < 0 || dst < 0 || src >= n || dst >= n) return {};
    if (src == dst) return {src};

    std::vector<std::vector<int>> graph(topo.rooms.size());
    for (const auto& [u, v] : topo.connections) {
        graph[static_cast<std::size_t>(u)].push_back(v);
        graph[static_cast<std::size_t>(v)].push_back(u);
    }

    std::vector<int> prev(topo.rooms.size(), -2);
    std::queue<int> frontier;
    prev[static_cast<std::size_t>(src)] = -1;
    frontier.push(src);

    while (!frontier.empty()) {
        const int cur = frontier.front();
        frontier.pop();
        if (cur == dst) break;
        for (int nb : graph[static_cast<std::size_t>(cur)]) {
            if (prev[static_cast<std::size_t>(nb)] != -2) continue;
            prev[static_cast<std::size_t>(nb)] = cur;
            frontier.push(nb);
        }
    }
    if (prev[static_cast<std::size_t>(dst)] == -2) return {};

    std::vector<int> chain;
    for (int node = dst; node != -1; node = prev[static_cast<std::size_t>(node)]) chain.push_back(node);
    std::reverse(chain.begin(), chain.end());
    return chain;
}

inline int tdRoomOf(const cv::Topology& topo, const ecs::Vec3& pos, float cell, int pad) noexcept {
    const int cx = static_cast<int>(std::lround(pos.x / cell)) + pad;
    const int cy = static_cast<int>(std::lround(pos.z / cell)) + pad;
    return topo.labelAt(cx, cy);
}

inline bool findDoorwayPos(const cv::Topology& topo, int a, int b, float cell, int pad,
                           ecs::Vec3& out) noexcept {
    for (const auto& d : topo.doorways) {
        if ((d.roomA == a && d.roomB == b) || (d.roomA == b && d.roomB == a)) {
            out = {(static_cast<float>(d.x) - static_cast<float>(pad)) * cell, 0.0f,
                   (static_cast<float>(d.y) - static_cast<float>(pad)) * cell};
            return true;
        }
    }
    return false;
}

} // namespace detail

inline TowerDefense loadTowerDefense(const LevelSpec& spec, const TdConfig& config) {
    TowerDefense board;
    board.config = config;
    board.rng = TdRng(config.seed);
    board.lives = config.startingLives;
    board.currency = config.startingCurrency;

    std::vector<cv::Polyline> lines;
    lines.reserve(spec.walls.size());
    for (const auto& w : spec.walls) {
        cv::Polyline poly;
        poly.reserve(w.polyline.size());
        for (const auto& pt : w.polyline) poly.push_back({pt.x, pt.z});
        lines.push_back(std::move(poly));
    }
    const cv::Topology topo = cv::buildTopology(lines, config.gridSize, config.gridPad);

    const Symbol* startSym = nullptr;
    const Symbol* endSym = nullptr;
    for (const auto& sym : spec.symbols) {
        const auto& t = sym.type;
        if (!startSym && (t == "entry" || t == "td_entry" || t == "spawn" || t == "start" || t == "player")) {
            startSym = &sym;
        } else if (!endSym && (t == "goal" || t == "td_goal" || t == "exit")) {
            endSym = &sym;
        } else if (t == "tower" || t == "td_tower") {
            board.towers.push_back({sym.position, config.towerRange, config.towerDps});
        }
    }
    if (!startSym || !endSym) return board;

    const int srcRoom = detail::tdRoomOf(topo, startSym->position, config.gridSize, config.gridPad);
    const int dstRoom = detail::tdRoomOf(topo, endSym->position, config.gridSize, config.gridPad);
    board.roomPath = detail::shortestRoomChain(topo, srcRoom, dstRoom);
    if (board.roomPath.empty()) return board;

    board.path.push_back(startSym->position);
    for (std::size_t i = 0; i + 1 < board.roomPath.size(); ++i) {
        ecs::Vec3 portal;
        if (detail::findDoorwayPos(topo, board.roomPath[i], board.roomPath[i + 1], config.gridSize,
                                   config.gridPad, portal)) {
            board.path.push_back(portal);
        }
    }
    board.path.push_back(endSym->position);
    board.valid = true;
    return board;
}

inline TowerDefense simulateTowerDefense(const LevelSpec& spec, const TdConfig& config, float dt,
                                         int maxSteps = 100000) {
    TowerDefense board = loadTowerDefense(spec, config);
    if (!board.valid) return board;
    for (int step = 0; step < maxSteps && !board.finished(); ++step) board.update(dt);
    return board;
}

} // namespace IKore::game
