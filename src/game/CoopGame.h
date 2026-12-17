#pragma once

#include "core/sim/StateHash.h"
#include "game/DoodleScene.h"
#include "game/DungeonGame.h"
#include "game/LevelFormat.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace IKore::game {

struct CoopAvatar {
    ecs::Vec3 position{};
    bool alive = true;
};

struct CoopGame {
    DungeonGame world;
    std::vector<CoopAvatar> avatars;
    GameStatus status = GameStatus::Playing;

    int aliveCount() const noexcept {
        return static_cast<int>(std::count_if(avatars.begin(), avatars.end(),
                                              [](const CoopAvatar& a) noexcept { return a.alive; }));
    }

    bool won() const noexcept { return status == GameStatus::Won; }
    bool lost() const noexcept { return status == GameStatus::Lost; }

    void step(const std::vector<GameInput>& inputs, float dt) {
        if (status != GameStatus::Playing) return;

        for (std::size_t i = 0; i < avatars.size(); ++i) {
            if (!avatars[i].alive) continue;
            const GameInput cmd = i < inputs.size() ? inputs[i] : GameInput{};
            const float mag = std::sqrt(cmd.moveX * cmd.moveX + cmd.moveZ * cmd.moveZ);
            if (mag > 1e-6f) {
                const float dist = world.playerSpeed * dt;
                avatars[i].position =
                    moveSlide(avatars[i].position, (cmd.moveX / mag) * dist, (cmd.moveZ / mag) * dist,
                              world.playerRadius);
            }
        }

        const auto anyAliveNear = [&](const ecs::Vec3& pt, float r) noexcept {
            return std::any_of(avatars.begin(), avatars.end(), [&](const CoopAvatar& av) noexcept {
                return av.alive && inRangeXZ(av.position, pt, r);
            });
        };

        for (auto& coin : world.coins) {
            if (!coin.collected && anyAliveNear(coin.position, world.playerRadius + world.coinRadius)) {
                coin.collected = true;
                ++world.coinsCollected;
            }
        }

        for (auto& key : world.keys) {
            if (!key.collected && anyAliveNear(key.position, world.playerRadius + world.keyRadius)) {
                key.collected = true;
                for (auto& door : world.lockedDoors) {
                    if (door.id == key.id) door.open = true;
                }
            }
        }

        for (auto& sw : world.switches) {
            const bool active = anyAliveNear(sw.position, world.playerRadius + world.switchRadius);
            if (active && !sw.wasPressed) {
                for (auto& tw : world.toggleWalls) {
                    if (tw.id == sw.id) tw.solid = !tw.solid;
                }
            }
            sw.wasPressed = active;
        }

        const auto killNear = [&](const ecs::Vec3& threat, float r) noexcept {
            for (auto& av : avatars) {
                if (av.alive && inRangeXZ(av.position, threat, r)) av.alive = false;
            }
        };

        for (auto& foe : world.enemies) {
            const int target = closestLiving(foe.position);
            if (target >= 0) {
                const ecs::Vec3& dst = avatars[static_cast<std::size_t>(target)].position;
                const float dx = dst.x - foe.position.x;
                const float dz = dst.z - foe.position.z;
                const float dist = std::sqrt(dx * dx + dz * dz);
                if (dist > 1e-6f) {
                    const float stepDist = world.enemySpeed * dt;
                    foe.position = moveSlide(foe.position, (dx / dist) * stepDist,
                                             (dz / dist) * stepDist, world.enemyRadius);
                }
            }
            killNear(foe.position, world.playerRadius + world.enemyRadius);
        }

        for (const auto& hz : world.hazards) {
            killNear(hz.position, world.playerRadius + world.hazardRadius);
        }

        if (aliveCount() == 0) {
            status = GameStatus::Lost;
            return;
        }
        if (world.coinsCollected >= world.totalCoins && world.hasExit && allAliveAtExit()) {
            status = GameStatus::Won;
        }
    }

    bool allAliveAtExit() const noexcept {
        bool hasLiving = false;
        const float reach = world.playerRadius + world.exitRadius;
        for (const auto& av : avatars) {
            if (!av.alive) continue;
            hasLiving = true;
            if (!inRangeXZ(av.position, world.exitPosition, reach)) return false;
        }
        return hasLiving;
    }

private:
    static bool inRangeXZ(const ecs::Vec3& a, const ecs::Vec3& b, float r) noexcept {
        const float dx = a.x - b.x;
        const float dz = a.z - b.z;
        return dx * dx + dz * dz <= r * r;
    }

    ecs::Vec3 moveSlide(const ecs::Vec3& origin, float dx, float dz, float r) const noexcept {
        const ecs::Vec3 tries[3] = {
            {origin.x + dx, origin.y, origin.z + dz},
            {origin.x + dx, origin.y, origin.z},
            {origin.x, origin.y, origin.z + dz},
        };
        for (const auto& cand : tries) {
            if (!world.blocked(cand, r)) return cand;
        }
        return origin;
    }

    int closestLiving(const ecs::Vec3& from) const noexcept {
        int picked = -1;
        float minSq = 0.0f;
        for (std::size_t i = 0; i < avatars.size(); ++i) {
            if (!avatars[i].alive) continue;
            const float dx = avatars[i].position.x - from.x;
            const float dz = avatars[i].position.z - from.z;
            const float dSq = dx * dx + dz * dz;
            if (picked < 0 || dSq < minSq) {
                picked = static_cast<int>(i);
                minSq = dSq;
            }
        }
        return picked;
    }
};

inline CoopGame makeCoopGame(const DungeonGame& base, int numAvatars) {
    CoopGame game;
    game.world = base;
    const int count = std::max(1, numAvatars);
    game.avatars.assign(static_cast<std::size_t>(count), CoopAvatar{base.playerPosition, true});
    return game;
}

inline CoopGame makeCoopGameJson(const std::string& levelJson, int numAvatars) {
    LevelSpec spec;
    if (!fromLevelJson(levelJson, spec)) return {};
    return makeCoopGame(loadGame(convert(spec)), numAvatars);
}

inline std::uint64_t coopDigest(const CoopGame& g) noexcept {
    sim::StateHash hasher;
    const auto mixFloat = [&hasher](float v) noexcept {
        std::uint32_t raw = 0;
        std::memcpy(&raw, &v, sizeof(raw));
        hasher.addU32(raw);
    };
    const auto mixFlag = [&hasher](bool b) noexcept { hasher.addU32(b ? 1u : 0u); };

    hasher.addI32(static_cast<std::int32_t>(g.status));
    hasher.addI32(g.world.coinsCollected);
    for (const auto& av : g.avatars) {
        mixFloat(av.position.x);
        mixFloat(av.position.z);
        mixFlag(av.alive);
    }
    for (const auto& coin : g.world.coins) mixFlag(coin.collected);
    for (const auto& key : g.world.keys) mixFlag(key.collected);
    for (const auto& door : g.world.lockedDoors) mixFlag(door.open);
    for (const auto& sw : g.world.switches) mixFlag(sw.wasPressed);
    for (const auto& wall : g.world.toggleWalls) mixFlag(wall.solid);
    for (const auto& foe : g.world.enemies) {
        mixFloat(foe.position.x);
        mixFloat(foe.position.z);
    }
    return hasher.digest();
}

class CoopSession {
public:
    CoopSession(const std::string& levelJson, int numAvatars, float dt = 1.0f / 60.0f)
        : game_(makeCoopGameJson(levelJson, numAvatars)), dt_(dt) {}

    CoopSession(const DungeonGame& base, int numAvatars, float dt = 1.0f / 60.0f)
        : game_(makeCoopGame(base, numAvatars)), dt_(dt) {}

    bool valid() const noexcept { return !game_.avatars.empty(); }

    void advance(const std::vector<GameInput>& inputs) {
        game_.step(inputs, dt_);
        ++tick_;
    }

    int tick() const noexcept { return tick_; }
    GameStatus status() const noexcept { return game_.status; }
    const CoopGame& game() const noexcept { return game_; }
    std::uint64_t digest() const noexcept { return coopDigest(game_); }

private:
    CoopGame game_;
    float dt_;
    int tick_ = 0;
};

} // namespace IKore::game
