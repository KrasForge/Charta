#pragma once

#include "cv/Topology.h"
#include "game/DoodleScene.h"
#include "game/DungeonGame.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace IKore::game {

struct MultiRoomOptions {
    float cellWorld = 2.0f;
    float wallHeight = 3.0f;
};

struct MultiRoomResult {
    SceneDescription scene;
    int roomCount = 0;
    int doorwayCount = 0;
    int coinCount = 0;
};

inline MultiRoomResult buildMultiRoom(const cv::Topology& topo, const MultiRoomOptions& opt = {}) {
    MultiRoomResult res;
    const float cell = opt.cellWorld > 1e-4f ? opt.cellWorld : 2.0f;
    const float height = opt.wallHeight > 1e-4f ? opt.wallHeight : 3.0f;
    const int w = topo.width;
    const int h = topo.height;
    if (w <= 0 || h <= 0) return res;

    std::vector<std::uint8_t> passage(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0);
    for (const auto& door : topo.doorways) {
        if (door.x >= 0 && door.y >= 0 && door.x < w && door.y < h) {
            passage[static_cast<std::size_t>(door.y) * static_cast<std::size_t>(w) + door.x] = 1;
        }
    }
    res.doorwayCount = static_cast<int>(topo.doorways.size());

    std::vector<ecs::Vec3> roomAnchor(topo.rooms.size());
    std::vector<std::uint8_t> hasAnchor(topo.rooms.size(), 0);

    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const int rid = topo.labelAt(x, y);
            if (rid >= 0) {
                const auto idx = static_cast<std::size_t>(rid);
                if (idx < hasAnchor.size() && !hasAnchor[idx]) {
                    roomAnchor[idx] = {x * cell, 0.0f, y * cell};
                    hasAnchor[idx] = 1;
                }
                continue;
            }
            if (passage[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + x]) continue;
            const world::Box wallBox{{x * cell, height * 0.5f, y * cell}, {cell, height, cell}, 0.0f};
            res.scene.wallBoxes.push_back(wallBox);
            detail::appendBox(res.scene.wallMesh, wallBox.center, cell, height, cell, 0.0f);
        }
    }

    std::vector<int> insideIds;
    for (const auto& rm : topo.rooms) {
        if (!rm.isOutside) insideIds.push_back(rm.id);
    }
    std::sort(insideIds.begin(), insideIds.end());
    res.roomCount = static_cast<int>(insideIds.size());

    if (!insideIds.empty()) {
        res.scene.spawns.push_back({"player", roomAnchor[static_cast<std::size_t>(insideIds.front())], 0.0f});
        if (insideIds.size() >= 2) {
            res.scene.spawns.push_back({"exit", roomAnchor[static_cast<std::size_t>(insideIds.back())], 0.0f});
        }
        for (std::size_t i = 1; i + 1 < insideIds.size(); ++i) {
            res.scene.spawns.push_back({"coin", roomAnchor[static_cast<std::size_t>(insideIds[i])], 0.0f});
            ++res.coinCount;
        }
    }
    return res;
}

inline DungeonGame buildMultiRoomGame(const cv::Topology& topo, const MultiRoomOptions& opt = {}) {
    return loadGame(buildMultiRoom(topo, opt).scene);
}

} // namespace IKore::game
