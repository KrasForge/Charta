#pragma once

#include "game/DungeonGame.h"
#include "world/GeoJsonImporter.h"

#include <cmath>
#include <cstddef>
#include <vector>

namespace IKore::game {

struct CityGameOptions {
    float wallHeight = 3.0f;
    bool coinsAtIntersections = true;
    bool coinsAtRoadMidpoints = true;
    bool coinsAtPois = true;
    bool waterAsHazard = true;
    float hazardSpacing = 3.0f;
    bool barriersAsWalls = true;
};

namespace detail {

inline float sqDistXZ(const ecs::Vec3& a, const ecs::Vec3& b) noexcept {
    const float dx = a.x - b.x;
    const float dz = a.z - b.z;
    return dx * dx + dz * dz;
}

inline bool insidePolygonXZ(const std::vector<ecs::Vec3>& ring, float px, float pz) noexcept {
    bool hit = false;
    const std::size_t n = ring.size();
    for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
        const float zi = ring[i].z;
        const float zj = ring[j].z;
        if ((zi > pz) == (zj > pz)) continue;
        const float denom = (zj - zi) != 0.0f ? (zj - zi) : 1e-6f;
        if (px < (ring[j].x - ring[i].x) * (pz - zi) / denom + ring[i].x) hit = !hit;
    }
    return hit;
}

} // namespace detail

inline SceneDescription cityToScene(const world::City& city, const CityGameOptions& opt = {}) {
    SceneDescription scene;
    const float wallH = opt.wallHeight > 0.0f ? opt.wallHeight : 1.0f;

    for (const auto& b : city.buildings) {
        scene.wallBoxes.push_back(
            world::Box{{b.center.x, wallH * 0.5f, b.center.z}, {b.size.x, wallH, b.size.z}, 0.0f});
    }

    if (opt.barriersAsWalls) {
        for (const auto& bar : city.barriers) {
            for (std::size_t i = 0; i + 1 < bar.line.size(); ++i) {
                const auto& u = bar.line[i];
                const auto& v = bar.line[i + 1];
                const float dx = v.x - u.x;
                const float dz = v.z - u.z;
                const float len = std::sqrt(dx * dx + dz * dz);
                if (len <= 0.0f) continue;
                scene.wallBoxes.push_back(world::Box{
                    {(u.x + v.x) * 0.5f, wallH * 0.5f, (u.z + v.z) * 0.5f},
                    {len, wallH, bar.width},
                    std::atan2(dz, dx),
                });
            }
        }
    }

    bool foundSpawn = false;
    ecs::Vec3 spawnPos{};
    for (const auto& road : city.roads) {
        if (road.centerline.size() >= 2) {
            spawnPos = road.centerline.front();
            foundSpawn = true;
            break;
        }
    }
    if (foundSpawn) {
        scene.spawns.push_back(EntitySpawn{"player", spawnPos, 0.0f});
        ecs::Vec3 exitPos = spawnPos;
        float maxD2 = -1.0f;
        for (const auto& road : city.roads) {
            if (road.centerline.empty()) continue;
            for (const auto& pt : {road.centerline.front(), road.centerline.back()}) {
                if (const float d2 = detail::sqDistXZ(spawnPos, pt); d2 > maxD2) {
                    maxD2 = d2;
                    exitPos = pt;
                }
            }
        }
        if (maxD2 > 0.0f) scene.spawns.push_back(EntitySpawn{"exit", exitPos, 0.0f});
    }

    if (opt.coinsAtPois && !city.pois.empty()) {
        for (const auto& poi : city.pois) {
            scene.spawns.push_back(EntitySpawn{"coin", {poi.position.x, 0.0f, poi.position.z}, 0.0f});
        }
    } else if (opt.coinsAtIntersections && !city.intersections.empty()) {
        for (const auto& node : city.intersections) scene.spawns.push_back(EntitySpawn{"coin", node, 0.0f});
    } else if (opt.coinsAtRoadMidpoints) {
        for (const auto& road : city.roads) {
            if (road.centerline.size() < 2) continue;
            const auto& u = road.centerline.front();
            const auto& v = road.centerline.back();
            scene.spawns.push_back(
                EntitySpawn{"coin", {(u.x + v.x) * 0.5f, 0.0f, (u.z + v.z) * 0.5f}, 0.0f});
        }
    }

    if (opt.waterAsHazard && opt.hazardSpacing > 0.0f) {
        for (const auto& reg : city.regions) {
            if (reg.kind != world::RegionKind::Water) continue;
            const float loX = reg.center.x - reg.size.x * 0.5f;
            const float hiX = reg.center.x + reg.size.x * 0.5f;
            const float loZ = reg.center.z - reg.size.z * 0.5f;
            const float hiZ = reg.center.z + reg.size.z * 0.5f;
            for (float z = loZ; z <= hiZ; z += opt.hazardSpacing) {
                for (float x = loX; x <= hiX; x += opt.hazardSpacing) {
                    if (detail::insidePolygonXZ(reg.footprint, x, z)) {
                        scene.spawns.push_back(EntitySpawn{"hazard", {x, 0.0f, z}, 0.0f});
                    }
                }
            }
        }
    }
    return scene;
}

inline DungeonGame loadCityGame(const world::City& city, const CityGameOptions& opt = {}) {
    return loadGame(cityToScene(city, opt));
}

} // namespace IKore::game
