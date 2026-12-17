#pragma once

#include "core/ecs/Registry.h"
#include "core/ecs/View.h"
#include "core/ecs/components/Components.h"
#include "game/DungeonGame.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace IKore::game {

class DungeonRuntime {
public:
    using DecorateFn = std::function<void(ecs::Registry&, ecs::Entity, const std::string&)>;

    DungeonRuntime() = default;
    explicit DungeonRuntime(DungeonGame sim) : sim_(std::move(sim)) {}

    DungeonGame& game() noexcept { return sim_; }
    const DungeonGame& game() const noexcept { return sim_; }

    ecs::Entity playerEntity() const noexcept { return player_; }
    const std::vector<ecs::Entity>& enemyEntities() const noexcept { return enemies_; }
    const std::vector<ecs::Entity>& coinEntities() const noexcept { return coins_; }
    ecs::Entity exitEntity() const noexcept { return exit_; }
    bool hasExitEntity() const noexcept { return hasExit_; }

    void spawnInto(ecs::Registry& reg, const DecorateFn& decorate = {}) {
        player_ = createActor(reg, sim_.playerPosition, "player", decorate);
        enemies_.clear();
        enemies_.reserve(sim_.enemies.size());
        for (const auto& foe : sim_.enemies) {
            enemies_.push_back(createActor(reg, foe.position, "enemy", decorate));
        }
        coins_.clear();
        coins_.reserve(sim_.coins.size());
        for (const auto& c : sim_.coins) {
            coins_.push_back(createActor(reg, c.position, "coin", decorate));
        }
        if (sim_.hasExit) {
            exit_ = createActor(reg, sim_.exitPosition, "exit", decorate);
            hasExit_ = true;
        }
    }

    void update(ecs::Registry& reg, const GameInput& in, float dt) {
        sim_.update(in, dt);
        syncTransforms(reg);
    }

    void syncTransforms(ecs::Registry& reg) {
        moveActor(reg, player_, sim_.playerPosition);
        const std::size_t nEnemies = std::min(enemies_.size(), sim_.enemies.size());
        for (std::size_t i = 0; i < nEnemies; ++i) moveActor(reg, enemies_[i], sim_.enemies[i].position);

        const std::size_t nCoins = std::min(coins_.size(), sim_.coins.size());
        for (std::size_t i = 0; i < nCoins; ++i) {
            if (sim_.coins[i].collected && reg.isValid(coins_[i])) reg.destroy(coins_[i]);
        }
    }

private:
    static ecs::Entity createActor(ecs::Registry& reg, const ecs::Vec3& pos, const std::string& kind,
                                   const DecorateFn& decorate) {
        const ecs::Entity e = reg.create();
        reg.add<ecs::Transform>(e, ecs::Transform{pos, {}, {1.0f, 1.0f, 1.0f}});
        reg.add<SpawnTag>(e, SpawnTag{kind});
        if (decorate) decorate(reg, e, kind);
        return e;
    }

    static void moveActor(ecs::Registry& reg, ecs::Entity e, const ecs::Vec3& pos) {
        if (reg.isValid(e) && reg.has<ecs::Transform>(e)) reg.get<ecs::Transform>(e).position = pos;
    }

    DungeonGame sim_;
    ecs::Entity player_{};
    std::vector<ecs::Entity> enemies_;
    std::vector<ecs::Entity> coins_;
    ecs::Entity exit_{};
    bool hasExit_ = false;
};

} // namespace IKore::game
