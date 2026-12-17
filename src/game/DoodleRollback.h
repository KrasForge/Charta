#pragma once

#include "core/sim/StateHash.h"
#include "game/DoodleScene.h"
#include "game/DungeonGame.h"
#include "game/LevelFormat.h"
#include "net/Rollback.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace IKore::game {

struct DoodleNetState {
    std::vector<DungeonGame> games;

    bool operator==(const DoodleNetState& rhs) const noexcept {
        const auto sameGame = [](const DungeonGame& lhs, const DungeonGame& other) noexcept {
            const auto sameVec = [](const auto& a, const auto& b, auto pred) noexcept {
                return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), pred);
            };
            return lhs.status == other.status &&
                   lhs.coinsCollected == other.coinsCollected &&
                   lhs.playerPosition.x == other.playerPosition.x &&
                   lhs.playerPosition.z == other.playerPosition.z &&
                   sameVec(lhs.coins, other.coins,
                           [](const Coin& x, const Coin& y) noexcept { return x.collected == y.collected; }) &&
                   sameVec(lhs.enemies, other.enemies,
                           [](const Enemy& x, const Enemy& y) noexcept {
                               return x.position.x == y.position.x && x.position.z == y.position.z;
                           }) &&
                   sameVec(lhs.keys, other.keys,
                           [](const Key& x, const Key& y) noexcept { return x.collected == y.collected; }) &&
                   sameVec(lhs.lockedDoors, other.lockedDoors,
                           [](const LockedDoor& x, const LockedDoor& y) noexcept { return x.open == y.open; }) &&
                   sameVec(lhs.switches, other.switches,
                           [](const Switch& x, const Switch& y) noexcept {
                               return x.wasPressed == y.wasPressed;
                           }) &&
                   sameVec(lhs.toggleWalls, other.toggleWalls,
                           [](const ToggleWall& x, const ToggleWall& y) noexcept { return x.solid == y.solid; }) &&
                   sameVec(lhs.projectiles, other.projectiles,
                           [](const Projectile& x, const Projectile& y) noexcept {
                               return x.position.x == y.position.x && x.position.z == y.position.z &&
                                      x.velocity.x == y.velocity.x && x.velocity.z == y.velocity.z &&
                                      x.life == y.life;
                           });
        };
        return games.size() == rhs.games.size() &&
               std::equal(games.begin(), games.end(), rhs.games.begin(), sameGame);
    }

    bool operator!=(const DoodleNetState& rhs) const noexcept { return !(*this == rhs); }
};

inline DoodleNetState makeDoodleNetState(const std::string& levelJson, int numPlayers) {
    DoodleNetState out;
    LevelSpec spec;
    if (!fromLevelJson(levelJson, spec)) return out;
    const int count = std::max(1, numPlayers);
    out.games.assign(static_cast<std::size_t>(count), loadGame(convert(spec)));
    return out;
}

inline void doodleStep(DoodleNetState& state, const std::vector<GameInput>& inputs, int /*frame*/,
                       float dt) {
    for (std::size_t idx = 0; idx < state.games.size(); ++idx) {
        const GameInput cmd = idx < inputs.size() ? inputs[idx] : GameInput{};
        state.games[idx].update(cmd, dt);
    }
}

inline net::RollbackSession<DoodleNetState, GameInput>::StepFn makeDoodleStepFn(float dt) {
    return [dt](DoodleNetState& state, const std::vector<GameInput>& inputs, int frame) {
        doodleStep(state, inputs, frame, dt);
    };
}

inline std::uint64_t stateDigest(const DoodleNetState& state) noexcept {
    sim::StateHash hasher;
    const auto mixFloat = [&hasher](float val) noexcept {
        std::uint32_t raw = 0;
        std::memcpy(&raw, &val, sizeof(raw));
        hasher.addU32(raw);
    };
    const auto mixFlag = [&hasher](bool flag) noexcept { hasher.addU32(flag ? 1u : 0u); };

    for (const auto& game : state.games) {
        hasher.addI32(static_cast<std::int32_t>(game.status));
        hasher.addI32(game.coinsCollected);
        mixFloat(game.playerPosition.x);
        mixFloat(game.playerPosition.z);
        for (const auto& coin : game.coins) mixFlag(coin.collected);
        for (const auto& foe : game.enemies) {
            mixFloat(foe.position.x);
            mixFloat(foe.position.z);
        }
        for (const auto& key : game.keys) mixFlag(key.collected);
        for (const auto& door : game.lockedDoors) mixFlag(door.open);
        for (const auto& sw : game.switches) mixFlag(sw.wasPressed);
        for (const auto& wall : game.toggleWalls) mixFlag(wall.solid);
        for (const auto& proj : game.projectiles) {
            mixFloat(proj.position.x);
            mixFloat(proj.position.z);
            mixFloat(proj.life);
        }
    }
    return hasher.digest();
}

} // namespace IKore::game
