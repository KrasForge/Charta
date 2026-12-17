#pragma once

#include "game/DungeonGame.h"
#include "game/Solver.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace IKore::game {

struct BotConfig {
    int tier = 2; // 1 = sloppy, 2 = moderate, 3 = direct.
    unsigned seed = 1;
};

inline std::vector<GameInput> botInputStream(const DungeonGame& base, const BotConfig& cfg,
                                             float dt = 1.0f / 60.0f, int maxSteps = 6000) {
    if (!solve(base).solvable) return {};

    const int level = std::clamp(cfg.tier, 1, 3);
    static constexpr int kIdlePct[3] = {20, 8, 0};
    static constexpr int kVeerPct[3] = {6, 0, 0};
    const int idleRate = kIdlePct[level - 1];
    const int veerRate = kVeerPct[level - 1];

    const unsigned mixed = cfg.seed * 2654435761u + static_cast<unsigned>(level);
    std::uint32_t prng = mixed ? mixed : 1u;
    const auto rollPct = [&prng]() noexcept {
        prng = prng * 1664525u + 1013904223u;
        return static_cast<int>(prng % 100u);
    };

    DungeonGame sim = base;
    std::vector<GameInput> stream;
    for (int step = 0; step < maxSteps && sim.status == GameStatus::Playing; ++step) {
        ecs::Vec3 goal = sim.exitPosition;
        float nearestSq = 1e30f;
        for (const auto& coin : sim.coins) {
            if (coin.collected) continue;
            const float dx = coin.position.x - sim.playerPosition.x;
            const float dz = coin.position.z - sim.playerPosition.z;
            const float dSq = dx * dx + dz * dz;
            if (dSq < nearestSq) {
                nearestSq = dSq;
                goal = coin.position;
            }
        }

        GameInput cmd{goal.x - sim.playerPosition.x, goal.z - sim.playerPosition.z};
        if (idleRate > 0 && rollPct() < idleRate) {
            cmd = {};
        } else if (veerRate > 0 && rollPct() < veerRate) {
            cmd = {-cmd.moveZ, cmd.moveX};
        }
        sim.update(cmd, dt);
        stream.push_back(cmd);
    }
    return stream;
}

struct BotRun {
    bool won = false;
    int steps = 0;
    std::vector<GameInput> inputs;
};

inline BotRun runBot(const DungeonGame& base, const BotConfig& cfg, float dt = 1.0f / 60.0f) {
    BotRun result;
    result.inputs = botInputStream(base, cfg, dt);
    DungeonGame sim = base;
    for (std::size_t idx = 0; idx < result.inputs.size(); ++idx) {
        sim.update(result.inputs[idx], dt);
        if (sim.won()) {
            result.won = true;
            result.steps = static_cast<int>(idx) + 1;
            break;
        }
        if (sim.lost()) break;
    }
    return result;
}

} // namespace IKore::game
