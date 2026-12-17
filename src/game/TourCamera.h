#pragma once

#include "game/DungeonGame.h"

#include <algorithm>
#include <cmath>

namespace IKore::game {

enum class CameraMode { TopDown, FirstPerson };

struct FirstPersonCamera {
    ecs::Vec3 position{};
    float yaw = 0.0f;
    float pitch = 0.0f;
    float eyeHeight = 1.6f;
    float lookSensitivity = 0.0025f;
    float pitchLimit = 1.5f;

    ecs::Vec3 forward() const noexcept {
        const float cPitch = std::cos(pitch);
        return {cPitch * std::cos(yaw), std::sin(pitch), cPitch * std::sin(yaw)};
    }

    ecs::Vec3 forwardHoriz() const noexcept { return {std::cos(yaw), 0.0f, std::sin(yaw)}; }
    ecs::Vec3 rightHoriz() const noexcept { return {std::sin(yaw), 0.0f, -std::cos(yaw)}; }

    void look(float dx, float dy) noexcept {
        yaw += dx * lookSensitivity;
        pitch = std::clamp(pitch + dy * lookSensitivity, -pitchLimit, pitchLimit);
    }
};

struct TourController {
    CameraMode mode = CameraMode::TopDown;
    FirstPersonCamera camera;
    float moveSpeed = 4.0f;
    float radius = 0.3f;

    bool isFirstPerson() const noexcept { return mode == CameraMode::FirstPerson; }

    void enterFirstPerson(const DungeonGame& game) noexcept {
        mode = CameraMode::FirstPerson;
        camera.position = {game.playerPosition.x, camera.eyeHeight, game.playerPosition.z};
    }

    void exitToTopDown() noexcept { mode = CameraMode::TopDown; }

    void toggle(const DungeonGame& game) noexcept {
        if (isFirstPerson()) exitToTopDown();
        else enterFirstPerson(game);
    }

    void walk(const DungeonGame& game, float forwardInput, float strafeInput, float dt) noexcept {
        if (!isFirstPerson()) return;
        const ecs::Vec3 fwd = camera.forwardHoriz();
        const ecs::Vec3 side = camera.rightHoriz();
        const float dist = moveSpeed * dt;
        const float dx = (fwd.x * forwardInput + side.x * strafeInput) * dist;
        const float dz = (fwd.z * forwardInput + side.z * strafeInput) * dist;

        const ecs::Vec3 origin = camera.position;
        const ecs::Vec3 tries[3] = {
            {origin.x + dx, camera.eyeHeight, origin.z + dz},
            {origin.x + dx, camera.eyeHeight, origin.z},
            {origin.x, camera.eyeHeight, origin.z + dz},
        };
        for (const auto& candidate : tries) {
            if (!game.hitsWall(candidate, radius)) {
                camera.position = candidate;
                return;
            }
        }
        camera.position.y = camera.eyeHeight;
    }
};

} // namespace IKore::game
