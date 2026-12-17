#pragma once

#include "core/ecs/components/Components.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <queue>
#include <utility>
#include <vector>

namespace IKore::world {

struct Obstacle {
    ecs::Vec3 center{};
    ecs::Vec3 size{};
    float yaw = 0.0f;
};

class NavGrid {
public:
    float minX = 0.0f;
    float minZ = 0.0f;
    float cellSize = 1.0f;
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> walkable; // row-major [cz * width + cx], 1 = passable

    bool inBounds(int cx, int cz) const {
        return cx >= 0 && cz >= 0 && cx < width && cz < height;
    }

    bool isWalkable(int cx, int cz) const {
        return inBounds(cx, cz) && walkable[static_cast<std::size_t>(cz) * width + cx] != 0;
    }

    int cellX(float wx) const { return static_cast<int>(std::floor((wx - minX) / cellSize)); }
    int cellZ(float wz) const { return static_cast<int>(std::floor((wz - minZ) / cellSize)); }

    ecs::Vec3 cellCenter(int cx, int cz) const {
        return {minX + (static_cast<float>(cx) + 0.5f) * cellSize, 0.0f,
                minZ + (static_cast<float>(cz) + 0.5f) * cellSize};
    }

    std::size_t walkableCount() const {
        return static_cast<std::size_t>(std::count_if(
            walkable.begin(), walkable.end(), [](std::uint8_t v) { return v != 0; }));
    }
};

} // namespace IKore::world

namespace IKore::charta_internal {

inline constexpr int kNavStepX[8] = {1, -1, 0, 0, 1, 1, -1, -1};
inline constexpr int kNavStepZ[8] = {0, 0, 1, -1, 1, -1, 1, -1};
inline constexpr float kNavDiagStep = 1.41421356f;

inline bool canTraverse8(const world::NavGrid& grid, int cx, int cz, int dir) {
    const int dx = kNavStepX[dir];
    const int dz = kNavStepZ[dir];
    if (!grid.isWalkable(cx + dx, cz + dz)) return false;
    if (dx != 0 && dz != 0) {
        return grid.isWalkable(cx + dx, cz) && grid.isWalkable(cx, cz + dz);
    }
    return true;
}

} // namespace IKore::charta_internal

namespace IKore::world {

inline NavGrid bake(float minX, float minZ, float maxX, float maxZ, float cellSize,
                    const std::vector<Obstacle>& obstacles, float agentRadius = 0.0f) {
    NavGrid grid;
    grid.minX = minX;
    grid.minZ = minZ;
    grid.cellSize = cellSize > 0.0f ? cellSize : 1.0f;
    grid.width = std::max(0, static_cast<int>(std::ceil((maxX - minX) / grid.cellSize)));
    grid.height = std::max(0, static_cast<int>(std::ceil((maxZ - minZ) / grid.cellSize)));
    grid.walkable.assign(static_cast<std::size_t>(grid.width) * grid.height, 1);

    for (const auto& obs : obstacles) {
        const float halfX = std::fabs(obs.size.x) * 0.5f;
        const float halfZ = std::fabs(obs.size.z) * 0.5f;
        const float ca = std::fabs(std::cos(obs.yaw));
        const float sa = std::fabs(std::sin(obs.yaw));
        const float extX = halfX * ca + halfZ * sa + agentRadius;
        const float extZ = halfX * sa + halfZ * ca + agentRadius;

        const int xLo = std::max(0, grid.cellX(obs.center.x - extX));
        const int xHi = std::min(grid.width - 1, grid.cellX(obs.center.x + extX));
        const int zLo = std::max(0, grid.cellZ(obs.center.z - extZ));
        const int zHi = std::min(grid.height - 1, grid.cellZ(obs.center.z + extZ));
        for (int cz = zLo; cz <= zHi; ++cz) {
            auto* row = grid.walkable.data() + static_cast<std::size_t>(cz) * grid.width;
            for (int cx = xLo; cx <= xHi; ++cx) row[cx] = 0;
        }
    }
    return grid;
}

inline std::vector<ecs::Vec3> findPath(const NavGrid& grid, const ecs::Vec3& start,
                                       const ecs::Vec3& goal) {
    const int sx = grid.cellX(start.x);
    const int sz = grid.cellZ(start.z);
    const int gx = grid.cellX(goal.x);
    const int gz = grid.cellZ(goal.z);
    if (!grid.isWalkable(sx, sz) || !grid.isWalkable(gx, gz)) return {};

    const int w = grid.width;
    const auto cellCount = static_cast<std::size_t>(w) * grid.height;
    const auto cellId = [w](int x, int z) { return z * w + x; };
    const auto octile = [gx, gz](int x, int z) {
        const auto dx = static_cast<float>(std::abs(x - gx));
        const auto dz = static_cast<float>(std::abs(z - gz));
        return dx + dz + (charta_internal::kNavDiagStep - 2.0f) * std::min(dx, dz);
    };

    std::vector<float> bestG(cellCount, std::numeric_limits<float>::infinity());
    std::vector<int> prev(cellCount, -1);
    std::vector<std::uint8_t> settled(cellCount, 0);

    using Entry = std::pair<float, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> frontier;

    const int startId = cellId(sx, sz);
    const int goalId = cellId(gx, gz);
    bestG[startId] = 0.0f;
    frontier.emplace(octile(sx, sz), startId);

    bool reached = false;
    while (!frontier.empty()) {
        const int cur = frontier.top().second;
        frontier.pop();
        if (settled[cur]) continue;
        settled[cur] = 1;
        if (cur == goalId) {
            reached = true;
            break;
        }
        const int cx = cur % w;
        const int cz = cur / w;
        for (int d = 0; d < 8; ++d) {
            if (!charta_internal::canTraverse8(grid, cx, cz, d)) continue;
            const int nx = cx + charta_internal::kNavStepX[d];
            const int nz = cz + charta_internal::kNavStepZ[d];
            const int nid = cellId(nx, nz);
            const float stepCost = (d >= 4) ? charta_internal::kNavDiagStep : 1.0f;
            const float candG = bestG[cur] + stepCost;
            if (candG < bestG[nid]) {
                bestG[nid] = candG;
                prev[nid] = cur;
                frontier.emplace(candG + octile(nx, nz), nid);
            }
        }
    }
    if (!reached) return {};

    std::vector<ecs::Vec3> waypoints;
    for (int id = goalId; id >= 0; id = prev[id]) {
        waypoints.push_back(grid.cellCenter(id % w, id / w));
    }
    std::reverse(waypoints.begin(), waypoints.end());
    return waypoints;
}

} // namespace IKore::world
