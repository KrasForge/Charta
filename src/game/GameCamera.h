#pragma once

#include "game/DungeonGame.h"
#include "game/DungeonRenderData.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace IKore::game {

enum class GameCameraMode { TopDown, Follow };

struct GameCamera {
    ecs::Vec3 eye{0.0f, 12.0f, 0.0f};
    ecs::Vec3 target{};
    ecs::Vec3 up{0.0f, 1.0f, 0.0f};

    GameCameraMode mode = GameCameraMode::TopDown;
    float height = 12.0f;
    float followDist = 8.0f;
    float followHeight = 7.0f;
    float smooth = 0.0f;

    ecs::Vec3 desiredEye(const ecs::Vec3& player) const noexcept {
        if (mode == GameCameraMode::TopDown) return {player.x, player.y + height, player.z};
        return {player.x, player.y + followHeight, player.z - followDist};
    }

    ecs::Vec3 desiredUp() const noexcept {
        return mode == GameCameraMode::TopDown ? ecs::Vec3{0.0f, 0.0f, 1.0f} : ecs::Vec3{0.0f, 1.0f, 0.0f};
    }

    void update(const ecs::Vec3& player, float = 0.0f) noexcept {
        const ecs::Vec3 goal = desiredEye(player);
        up = desiredUp();
        if (smooth <= 0.0f) {
            eye = goal;
            target = player;
            return;
        }
        const float alpha = std::min(1.0f, smooth);
        eye = eye + (goal - eye) * alpha;
        target = target + (player - target) * alpha;
    }

    void frameLevel(const ecs::Vec3& minB, const ecs::Vec3& maxB) noexcept {
        const ecs::Vec3 mid{(minB.x + maxB.x) * 0.5f, 0.0f, (minB.z + maxB.z) * 0.5f};
        const float extent = std::max(maxB.x - minB.x, maxB.z - minB.z);
        height = std::max(extent * 0.7f, 4.0f);
        mode = GameCameraMode::TopDown;
        target = mid;
        up = desiredUp();
        eye = {mid.x, mid.y + height, mid.z};
    }
};

inline void levelBounds(const DungeonGame& game, ecs::Vec3& minB, ecs::Vec3& maxB) noexcept {
    minB = maxB = game.playerPosition;
    const auto expand = [&](const ecs::Vec3& pt) noexcept {
        minB.x = std::min(minB.x, pt.x);
        maxB.x = std::max(maxB.x, pt.x);
        minB.z = std::min(minB.z, pt.z);
        maxB.z = std::max(maxB.z, pt.z);
    };
    for (const auto& w : game.walls) expand(w.center);
    for (const auto& c : game.coins) expand(c.position);
    if (game.hasExit) expand(game.exitPosition);
}

struct Theme {
    std::string name = "default";
    RenderColor background{0.10f, 0.10f, 0.12f};
    RenderColor wall{0.50f, 0.50f, 0.55f};
    RenderColor player{0.20f, 0.80f, 0.35f};
    RenderColor enemy{0.85f, 0.20f, 0.20f};
    RenderColor coin{0.92f, 0.85f, 0.20f};
    RenderColor exit{0.25f, 0.45f, 0.92f};
};

inline Theme dungeonTheme() {
    return {"dungeon",
            {0.06f, 0.06f, 0.10f},
            {0.38f, 0.40f, 0.52f},
            {0.30f, 0.85f, 0.55f},
            {0.90f, 0.25f, 0.30f},
            {0.95f, 0.82f, 0.25f},
            {0.30f, 0.55f, 0.95f}};
}

inline Theme grassTheme() {
    return {"grass",
            {0.30f, 0.55f, 0.30f},
            {0.55f, 0.42f, 0.28f},
            {0.20f, 0.45f, 0.90f},
            {0.85f, 0.35f, 0.10f},
            {0.98f, 0.88f, 0.30f},
            {0.90f, 0.30f, 0.75f}};
}

inline RenderColor themedColor(const std::string& type, const Theme& theme) noexcept {
    if (type == "wall") return theme.wall;
    if (type == "player") return theme.player;
    if (type.rfind("enemy", 0) == 0) return theme.enemy;
    if (type == "coin" || type == "treasure") return theme.coin;
    if (type == "exit" || type == "door") return theme.exit;
    return renderColorForType(type);
}

} // namespace IKore::game
