#pragma once

#include "core/ecs/Registry.h"
#include "core/ecs/View.h"
#include "core/ecs/components/Components.h"
#include "world/NavMesh.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <queue>
#include <utility>
#include <vector>

namespace IKore::sim {

struct CrowdAgent {
    float speed = 4.0f;
    float arriveRadius = 0.3f;
    bool arrived = false;
};

class FlowField {
public:
    float minX = 0.0f;
    float minZ = 0.0f;
    float cellSize = 1.0f;
    int width = 0;
    int height = 0;
    ecs::Vec3 goal{};
    std::vector<float> cost;
    std::vector<float> flowX;
    std::vector<float> flowZ;

    bool inBounds(int cx, int cz) const {
        return cx >= 0 && cz >= 0 && cx < width && cz < height;
    }

    int cellX(float wx) const { return static_cast<int>(std::floor((wx - minX) / cellSize)); }
    int cellZ(float wz) const { return static_cast<int>(std::floor((wz - minZ) / cellSize)); }

    bool reachable(int cx, int cz) const {
        return inBounds(cx, cz) &&
               std::isfinite(cost[static_cast<std::size_t>(cz) * width + cx]);
    }

    ecs::Vec3 directionAt(float wx, float wz) const {
        const int cx = cellX(wx);
        const int cz = cellZ(wz);
        if (!inBounds(cx, cz)) return {};
        const auto idx = static_cast<std::size_t>(cz) * width + cx;
        return {flowX[idx], 0.0f, flowZ[idx]};
    }
};

inline FlowField buildFlowField(const world::NavGrid& grid, const ecs::Vec3& goal) {
    FlowField ff;
    ff.minX = grid.minX;
    ff.minZ = grid.minZ;
    ff.cellSize = grid.cellSize;
    ff.width = grid.width;
    ff.height = grid.height;
    ff.goal = goal;

    const int w = grid.width;
    const int h = grid.height;
    const auto cells = static_cast<std::size_t>(w) * h;
    constexpr float kInf = std::numeric_limits<float>::infinity();
    ff.cost.assign(cells, kInf);
    ff.flowX.assign(cells, 0.0f);
    ff.flowZ.assign(cells, 0.0f);
    if (cells == 0) return ff;

    const int gx = grid.cellX(goal.x);
    const int gz = grid.cellZ(goal.z);
    if (!grid.isWalkable(gx, gz)) return ff;

    const auto at = [w](int x, int z) { return static_cast<std::size_t>(z) * w + x; };
    using Node = std::pair<float, int>;
    std::priority_queue<Node, std::vector<Node>, std::greater<Node>> pq;
    const int goalId = gz * w + gx;
    ff.cost[goalId] = 0.0f;
    pq.emplace(0.0f, goalId);

    while (!pq.empty()) {
        const auto [dist, cur] = pq.top();
        pq.pop();
        if (dist > ff.cost[cur]) continue;
        const int cx = cur % w;
        const int cz = cur / w;
        for (int d = 0; d < 8; ++d) {
            if (!charta_internal::canTraverse8(grid, cx, cz, d)) continue;
            const int nx = cx + charta_internal::kNavStepX[d];
            const int nz = cz + charta_internal::kNavStepZ[d];
            const float cand = dist + (d >= 4 ? charta_internal::kNavDiagStep : 1.0f);
            const std::size_t nIdx = at(nx, nz);
            if (cand < ff.cost[nIdx]) {
                ff.cost[nIdx] = cand;
                pq.emplace(cand, static_cast<int>(nIdx));
            }
        }
    }

    for (int cz = 0; cz < h; ++cz) {
        for (int cx = 0; cx < w; ++cx) {
            const std::size_t idx = at(cx, cz);
            if (!std::isfinite(ff.cost[idx]) || (cx == gx && cz == gz)) continue;
            float bestCost = ff.cost[idx];
            int pickX = 0;
            int pickZ = 0;
            for (int d = 0; d < 8; ++d) {
                if (!charta_internal::canTraverse8(grid, cx, cz, d)) continue;
                const int nx = cx + charta_internal::kNavStepX[d];
                const int nz = cz + charta_internal::kNavStepZ[d];
                if (const float nbCost = ff.cost[at(nx, nz)]; nbCost < bestCost) {
                    bestCost = nbCost;
                    pickX = charta_internal::kNavStepX[d];
                    pickZ = charta_internal::kNavStepZ[d];
                }
            }
            if (pickX != 0 || pickZ != 0) {
                const float inv = 1.0f / std::sqrt(static_cast<float>(pickX * pickX + pickZ * pickZ));
                ff.flowX[idx] = static_cast<float>(pickX) * inv;
                ff.flowZ[idx] = static_cast<float>(pickZ) * inv;
            }
        }
    }
    return ff;
}

inline ecs::Entity spawnAgent(ecs::Registry& reg, const ecs::Vec3& pos, float speed = 4.0f,
                              float arriveRadius = 0.3f) {
    const ecs::Entity e = reg.create();
    reg.add<ecs::Transform>(e, ecs::Transform{pos, {}, {1.0f, 1.0f, 1.0f}});
    reg.add<CrowdAgent>(e, CrowdAgent{speed, arriveRadius, false});
    return e;
}

inline int steerCrowd(ecs::Registry& reg, const world::NavGrid& grid, const FlowField& field,
                      float dt) {
    const float gx = field.goal.x;
    const float gz = field.goal.z;
    const int goalCx = grid.cellX(gx);
    const int goalCz = grid.cellZ(gz);
    int active = 0;

    reg.view<ecs::Transform, CrowdAgent>().each([&](ecs::Entity, ecs::Transform& tf, CrowdAgent& ag) {
        if (ag.arrived) return;

        const float dx = gx - tf.position.x;
        const float dz = gz - tf.position.z;
        const float dist = std::sqrt(dx * dx + dz * dz);
        if (dist <= ag.arriveRadius) {
            tf.position.x = gx;
            tf.position.z = gz;
            ag.arrived = true;
            return;
        }

        const int cx = grid.cellX(tf.position.x);
        const int cz = grid.cellZ(tf.position.z);
        ecs::Vec3 dir = (cx == goalCx && cz == goalCz) ? ecs::Vec3{} : field.directionAt(tf.position.x, tf.position.z);
        if (dir.x == 0.0f && dir.z == 0.0f && dist > 0.0f) {
            const float inv = 1.0f / dist;
            dir = {dx * inv, 0.0f, dz * inv};
        }

        const float moveDist = std::min(ag.speed * dt, dist);
        const float nextX = tf.position.x + dir.x * moveDist;
        const float nextZ = tf.position.z + dir.z * moveDist;
        const int curCx = grid.cellX(tf.position.x);
        const int curCz = grid.cellZ(tf.position.z);
        const int nextCx = grid.cellX(nextX);
        const int nextCz = grid.cellZ(nextZ);

        if (grid.isWalkable(nextCx, nextCz)) {
            tf.position.x = nextX;
            tf.position.z = nextZ;
        } else if (grid.isWalkable(nextCx, curCz)) {
            tf.position.x = nextX;
        } else if (grid.isWalkable(curCx, nextCz)) {
            tf.position.z = nextZ;
        }
        ++active;
    });
    return active;
}

} // namespace IKore::sim
