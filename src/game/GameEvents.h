#pragma once

#include "game/DungeonGame.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace IKore::game {

enum class GameEventType { CoinPickup, KeyPickup, DoorOpen, SwitchToggle, Win, Lose };

struct GameEvent {
    GameEventType type = GameEventType::CoinPickup;
    ecs::Vec3 position{};
};

struct EffectSpec {
    int particles = 0;
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    std::string sound;
};

inline EffectSpec effectFor(GameEventType kind) {
    switch (kind) {
        case GameEventType::CoinPickup: return {14, 0.92f, 0.85f, 0.20f, "coin"};
        case GameEventType::KeyPickup: return {16, 0.95f, 0.80f, 0.20f, "key"};
        case GameEventType::DoorOpen: return {10, 0.60f, 0.40f, 0.20f, "door"};
        case GameEventType::SwitchToggle: return {8, 0.40f, 0.85f, 0.90f, "switch"};
        case GameEventType::Win: return {40, 0.20f, 0.80f, 0.35f, "win"};
        case GameEventType::Lose: return {30, 0.90f, 0.20f, 0.15f, "lose"};
    }
    return {};
}

inline EffectSpec effectFor(const GameEvent& ev) { return effectFor(ev.type); }

inline std::vector<GameEvent> detectEvents(const DungeonGame& prev, const DungeonGame& curr) {
    std::vector<GameEvent> out;
    for (std::size_t i = 0; i < std::min(prev.coins.size(), curr.coins.size()); ++i) {
        if (!prev.coins[i].collected && curr.coins[i].collected) {
            out.push_back({GameEventType::CoinPickup, curr.coins[i].position});
        }
    }
    for (std::size_t i = 0; i < std::min(prev.keys.size(), curr.keys.size()); ++i) {
        if (!prev.keys[i].collected && curr.keys[i].collected) {
            out.push_back({GameEventType::KeyPickup, curr.keys[i].position});
        }
    }
    for (std::size_t i = 0; i < std::min(prev.lockedDoors.size(), curr.lockedDoors.size()); ++i) {
        if (!prev.lockedDoors[i].open && curr.lockedDoors[i].open) {
            out.push_back({GameEventType::DoorOpen, curr.lockedDoors[i].box.center});
        }
    }
    for (std::size_t i = 0; i < std::min(prev.switches.size(), curr.switches.size()); ++i) {
        if (!prev.switches[i].wasPressed && curr.switches[i].wasPressed) {
            out.push_back({GameEventType::SwitchToggle, curr.switches[i].position});
        }
    }
    if (prev.status == GameStatus::Playing && curr.status == GameStatus::Won) {
        out.push_back({GameEventType::Win, curr.playerPosition});
    }
    if (prev.status == GameStatus::Playing && curr.status == GameStatus::Lost) {
        out.push_back({GameEventType::Lose, curr.playerPosition});
    }
    return out;
}

inline std::vector<GameEvent> stepAndDetect(DungeonGame& game, const GameInput& in, float dt) {
    const DungeonGame snapshot = game;
    game.update(in, dt);
    return detectEvents(snapshot, game);
}

} // namespace IKore::game
