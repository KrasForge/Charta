#pragma once

#include "game/DoodleScene.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <string>
#include <vector>

namespace IKore::game {

enum class GameStatus { Playing, Won, Lost };

struct GameInput {
    float moveX = 0.0f;
    float moveZ = 0.0f;

    bool operator==(const GameInput& rhs) const {
        return moveX == rhs.moveX && moveZ == rhs.moveZ;
    }
    bool operator!=(const GameInput& rhs) const { return !(*this == rhs); }
};

struct Coin {
    ecs::Vec3 position{};
    bool collected = false;
};

enum class EnemyBehavior { Chase, Patrol, Flee, Ranged };

struct Enemy {
    ecs::Vec3 position{};
    EnemyBehavior behavior = EnemyBehavior::Chase;
    ecs::Vec3 home{};
    int patrolAxis = 0; // 0 = X, 1 = Z
    int patrolDir = 1;
    float patrolRange = 3.0f;
    float fireCooldown = 0.0f;
};

struct Projectile {
    ecs::Vec3 position{};
    ecs::Vec3 velocity{};
    float life = 0.0f;
};

struct Key {
    ecs::Vec3 position{};
    int id = 0;
    bool collected = false;
};

struct LockedDoor {
    world::Box box{};
    int id = 0;
    bool open = false;
};

struct Switch {
    ecs::Vec3 position{};
    int id = 0;
    bool wasPressed = false;
};

struct ToggleWall {
    world::Box box{};
    int id = 0;
    bool solid = true;
};

struct Hazard {
    ecs::Vec3 position{};
};

struct Block {
    ecs::Vec3 position{};
};

struct DungeonGame {
    std::vector<world::Box> walls;
    ecs::Vec3 playerPosition{};
    std::vector<Coin> coins;
    std::vector<Enemy> enemies;
    ecs::Vec3 exitPosition{};
    bool hasExit = false;

    std::vector<Key> keys;
    std::vector<LockedDoor> lockedDoors;
    std::vector<Switch> switches;
    std::vector<ToggleWall> toggleWalls;
    std::vector<Hazard> hazards;
    std::vector<Block> blocks;
    std::vector<Projectile> projectiles;

    float playerSpeed = 4.0f;
    float enemySpeed = 2.0f;
    float playerRadius = 0.4f;
    float enemyRadius = 0.4f;
    float coinRadius = 0.4f;
    float exitRadius = 0.6f;
    float keyRadius = 0.4f;
    float switchRadius = 0.5f;
    float hazardRadius = 0.4f;
    float featureSize = 1.0f;
    float blockGrid = 1.0f;
    float projectileSpeed = 6.0f;
    float projectileRadius = 0.25f;
    float rangedFireInterval = 1.0f;
    float projectileLife = 3.0f;

    GameStatus status = GameStatus::Playing;
    int coinsCollected = 0;
    int totalCoins = 0;

    int coinsRemaining() const { return totalCoins - coinsCollected; }
    bool won() const { return status == GameStatus::Won; }
    bool lost() const { return status == GameStatus::Lost; }

    bool hitsWall(const ecs::Vec3& pt, float r) const {
        for (const auto& w : walls) {
            if (overlapsBox(pt, r, w)) return true;
        }
        return false;
    }

    bool blocked(const ecs::Vec3& pt, float r) const {
        if (hitsWall(pt, r)) return true;
        for (const auto& d : lockedDoors) {
            if (!d.open && overlapsBox(pt, r, d.box)) return true;
        }
        for (const auto& tw : toggleWalls) {
            if (tw.solid && overlapsBox(pt, r, tw.box)) return true;
        }
        for (const auto& blk : blocks) {
            if (overlapsBox(pt, r, makeBlockBox(blk))) return true;
        }
        return false;
    }

    void update(const GameInput& in, float dt) {
        if (status != GameStatus::Playing) return;

        const float mag = std::sqrt(in.moveX * in.moveX + in.moveZ * in.moveZ);
        if (mag > 1e-6f) {
            if (!blocks.empty()) pushAhead(in);
            const float step = playerSpeed * dt;
            playerPosition =
                moveWithSlide(playerPosition, (in.moveX / mag) * step, (in.moveZ / mag) * step, playerRadius);
        }

        for (auto& c : coins) {
            if (!c.collected && nearXZ(playerPosition, c.position, playerRadius + coinRadius)) {
                c.collected = true;
                ++coinsCollected;
            }
        }

        for (auto& k : keys) {
            if (!k.collected && nearXZ(playerPosition, k.position, playerRadius + keyRadius)) {
                k.collected = true;
                for (auto& d : lockedDoors) {
                    if (d.id == k.id) d.open = true;
                }
            }
        }

        for (auto& sw : switches) {
            const bool active = nearXZ(playerPosition, sw.position, playerRadius + switchRadius);
            if (active && !sw.wasPressed) {
                for (auto& tw : toggleWalls) {
                    if (tw.id == sw.id) tw.solid = !tw.solid;
                }
            }
            sw.wasPressed = active;
        }

        for (const auto& h : hazards) {
            if (nearXZ(playerPosition, h.position, playerRadius + hazardRadius)) {
                status = GameStatus::Lost;
                return;
            }
        }

        for (auto& e : enemies) {
            stepEnemy(e, dt);
            if (nearXZ(playerPosition, e.position, playerRadius + enemyRadius)) {
                status = GameStatus::Lost;
                return;
            }
        }

        for (auto& p : projectiles) {
            p.position.x += p.velocity.x * dt;
            p.position.z += p.velocity.z * dt;
            p.life -= dt;
            if (nearXZ(playerPosition, p.position, playerRadius + projectileRadius)) {
                status = GameStatus::Lost;
                return;
            }
        }
        projectiles.erase(std::remove_if(projectiles.begin(), projectiles.end(),
                                         [](const Projectile& p) { return p.life <= 0.0f; }),
                          projectiles.end());

        if (coinsCollected >= totalCoins && hasExit &&
            nearXZ(playerPosition, exitPosition, playerRadius + exitRadius)) {
            status = GameStatus::Won;
        }
    }

private:
    static bool nearXZ(const ecs::Vec3& a, const ecs::Vec3& b, float r) noexcept {
        const float dx = a.x - b.x;
        const float dz = a.z - b.z;
        return dx * dx + dz * dz <= r * r;
    }

    static bool overlapsBox(const ecs::Vec3& pt, float r, const world::Box& box) noexcept {
        const float cs = std::cos(box.yaw);
        const float sn = std::sin(box.yaw);
        const float rx = pt.x - box.center.x;
        const float rz = pt.z - box.center.z;
        const float lx = rx * cs + rz * sn;
        const float lz = -rx * sn + rz * cs;
        const float hx = std::fabs(box.size.x) * 0.5f;
        const float hz = std::fabs(box.size.z) * 0.5f;
        const float cx = std::clamp(lx, -hx, hx);
        const float cz = std::clamp(lz, -hz, hz);
        const float dx = lx - cx;
        const float dz = lz - cz;
        return dx * dx + dz * dz <= r * r;
    }

    world::Box makeBlockBox(const Block& blk) const noexcept {
        return {{blk.position.x, blockGrid * 0.5f, blk.position.z}, {blockGrid, blockGrid, blockGrid}, 0.0f};
    }

    ecs::Vec3 moveWithSlide(const ecs::Vec3& pos, float dx, float dz, float r) const noexcept {
        const ecs::Vec3 candidates[3] = {
            {pos.x + dx, pos.y, pos.z + dz},
            {pos.x + dx, pos.y, pos.z},
            {pos.x, pos.y, pos.z + dz},
        };
        for (const auto& c : candidates) {
            if (!blocked(c, r)) return c;
        }
        return pos;
    }

    void stepEnemy(Enemy& e, float dt) {
        if (e.behavior == EnemyBehavior::Chase || e.behavior == EnemyBehavior::Flee) {
            const float sign = e.behavior == EnemyBehavior::Chase ? 1.0f : -1.0f;
            const float dx = sign * (playerPosition.x - e.position.x);
            const float dz = sign * (playerPosition.z - e.position.z);
            const float dist = std::sqrt(dx * dx + dz * dz);
            if (dist > 1e-6f) {
                const float step = enemySpeed * dt;
                e.position = moveWithSlide(e.position, (dx / dist) * step, (dz / dist) * step, enemyRadius);
            }
        } else if (e.behavior == EnemyBehavior::Patrol) {
            const float step = enemySpeed * dt * static_cast<float>(e.patrolDir);
            const ecs::Vec3 next =
                moveWithSlide(e.position, e.patrolAxis == 0 ? step : 0.0f, e.patrolAxis == 1 ? step : 0.0f,
                              enemyRadius);
            const bool halted = next.x == e.position.x && next.z == e.position.z;
            e.position = next;
            const float offset = e.patrolAxis == 0 ? (e.position.x - e.home.x) : (e.position.z - e.home.z);
            if (halted || std::fabs(offset) >= e.patrolRange) e.patrolDir = -e.patrolDir;
        } else if (e.behavior == EnemyBehavior::Ranged) {
            e.fireCooldown -= dt;
            if (e.fireCooldown <= 0.0f) {
                const float dx = playerPosition.x - e.position.x;
                const float dz = playerPosition.z - e.position.z;
                const float dist = std::sqrt(dx * dx + dz * dz);
                if (dist > 1e-6f) {
                    projectiles.push_back(Projectile{
                        e.position,
                        {(dx / dist) * projectileSpeed, 0.0f, (dz / dist) * projectileSpeed},
                        projectileLife,
                    });
                }
                e.fireCooldown = rangedFireInterval;
            }
        }
    }

    bool canPlaceBlock(const ecs::Vec3& dst, const Block* self) const noexcept {
        const float r = blockGrid * 0.5f - 1e-3f;
        if (hitsWall(dst, r)) return false;
        for (const auto& d : lockedDoors) {
            if (!d.open && overlapsBox(dst, r, d.box)) return false;
        }
        for (const auto& tw : toggleWalls) {
            if (tw.solid && overlapsBox(dst, r, tw.box)) return false;
        }
        for (const auto& other : blocks) {
            if (&other == self) continue;
            if (std::fabs(dst.x - other.position.x) < blockGrid - 1e-3f &&
                std::fabs(dst.z - other.position.z) < blockGrid - 1e-3f) {
                return false;
            }
        }
        return true;
    }

    void pushAhead(const GameInput& in) noexcept {
        float dirX = 0.0f;
        float dirZ = 0.0f;
        if (std::fabs(in.moveX) >= std::fabs(in.moveZ)) {
            dirX = in.moveX > 0.0f ? 1.0f : (in.moveX < 0.0f ? -1.0f : 0.0f);
        } else {
            dirZ = in.moveZ > 0.0f ? 1.0f : (in.moveZ < 0.0f ? -1.0f : 0.0f);
        }
        if (dirX == 0.0f && dirZ == 0.0f) return;

        const float half = blockGrid * 0.5f;
        const float reach = playerRadius + half + 0.05f;
        const float probeX = playerPosition.x + dirX * reach;
        const float probeZ = playerPosition.z + dirZ * reach;
        for (auto& blk : blocks) {
            if (std::fabs(probeX - blk.position.x) > half || std::fabs(probeZ - blk.position.z) > half) {
                continue;
            }
            const ecs::Vec3 dest{blk.position.x + dirX * blockGrid, blk.position.y,
                                 blk.position.z + dirZ * blockGrid};
            if (canPlaceBlock(dest, &blk)) blk.position = dest;
            return;
        }
    }
};

namespace detail {

inline std::string splitSpawnTag(const std::string& raw, int& linkId) {
    const std::size_t sep = raw.find('@');
    if (sep == std::string::npos) {
        linkId = 0;
        return raw;
    }
    linkId = std::atoi(raw.c_str() + sep + 1);
    return raw.substr(0, sep);
}

inline world::Box squareFeatureBox(const ecs::Vec3& pos, float yaw, float side) noexcept {
    return {{pos.x, side * 0.5f, pos.z}, {side, side, side}, yaw};
}

} // namespace detail

inline DungeonGame loadGame(const SceneDescription& scene) {
    DungeonGame g;
    g.walls = scene.wallBoxes;
    for (const auto& sp : scene.spawns) {
        int linkId = 0;
        const std::string kind = detail::splitSpawnTag(sp.type, linkId);
        if (kind == "player") {
            g.playerPosition = sp.position;
        } else if (kind == "enemy" || kind == "enemy_patrol" || kind == "enemy_flee" ||
                   kind == "enemy_ranged") {
            Enemy foe;
            foe.position = sp.position;
            foe.home = sp.position;
            if (kind == "enemy_patrol") foe.behavior = EnemyBehavior::Patrol;
            else if (kind == "enemy_flee") foe.behavior = EnemyBehavior::Flee;
            else if (kind == "enemy_ranged") foe.behavior = EnemyBehavior::Ranged;
            g.enemies.push_back(foe);
        } else if (kind == "treasure" || kind == "coin") {
            g.coins.push_back(Coin{sp.position, false});
        } else if (kind == "door" || kind == "exit") {
            g.exitPosition = sp.position;
            g.hasExit = true;
        } else if (kind == "key") {
            g.keys.push_back(Key{sp.position, linkId, false});
        } else if (kind == "lock" || kind == "lockeddoor") {
            g.lockedDoors.push_back(
                LockedDoor{detail::squareFeatureBox(sp.position, sp.yaw, g.featureSize), linkId, false});
        } else if (kind == "switch") {
            g.switches.push_back(Switch{sp.position, linkId, false});
        } else if (kind == "toggle" || kind == "togglewall") {
            g.toggleWalls.push_back(
                ToggleWall{detail::squareFeatureBox(sp.position, sp.yaw, g.featureSize), linkId, true});
        } else if (kind == "hazard" || kind == "spike") {
            g.hazards.push_back(Hazard{sp.position});
        } else if (kind == "block") {
            g.blocks.push_back(Block{sp.position});
        }
    }
    g.totalCoins = static_cast<int>(g.coins.size());
    return g;
}

} // namespace IKore::game
