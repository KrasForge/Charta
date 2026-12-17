#pragma once

#include "cv/Vectorize.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <set>
#include <utility>
#include <vector>

namespace IKore::cv {

struct Room {
    int id = -1;
    int area = 0;
    bool isOutside = false;
    float cx = 0.0f;
    float cy = 0.0f;
};

struct Doorway {
    int x = 0;
    int y = 0;
    int roomA = -1;
    int roomB = -1;
    bool toOutside = false;
};

struct Topology {
    int width = 0;
    int height = 0;
    std::vector<int> label; // -1 = wall or doorway, >= 0 = room id
    std::vector<Room> rooms;
    std::vector<Doorway> doorways;
    std::vector<std::pair<int, int>> connections;
    int ambiguousGaps = 0;

    int labelAt(int x, int y) const noexcept {
        if (x < 0 || y < 0 || x >= width || y >= height) return -1;
        return label[static_cast<std::size_t>(y) * width + x];
    }

    int interiorRoomCount() const noexcept {
        int count = 0;
        for (const auto& rm : rooms) count += !rm.isOutside;
        return count;
    }

    bool connected(int a, int b) const noexcept {
        const std::pair<int, int> edge{std::min(a, b), std::max(a, b)};
        return std::find(connections.begin(), connections.end(), edge) != connections.end();
    }

    bool reachable(int a, int b) const {
        if (a == b) return true;
        const int n = static_cast<int>(rooms.size());
        if (a < 0 || b < 0 || a >= n || b >= n) return false;
        std::vector<std::vector<int>> graph(rooms.size());
        for (const auto& [u, v] : connections) {
            graph[u].push_back(v);
            graph[v].push_back(u);
        }
        std::vector<std::uint8_t> seen(rooms.size(), 0);
        std::vector<int> q{a};
        seen[a] = 1;
        while (!q.empty()) {
            const int cur = q.back();
            q.pop_back();
            if (cur == b) return true;
            for (int nb : graph[cur]) {
                if (!seen[nb]) {
                    seen[nb] = 1;
                    q.push_back(nb);
                }
            }
        }
        return false;
    }
};

inline Topology buildTopologyFromGrid(const Mask& walls) {
    const int w = walls.width;
    const int h = walls.height;
    const auto solid = [&](int x, int y) noexcept { return walls.get(x, y) != 0; };

    Mask barriers = walls;
    std::vector<std::pair<int, int>> gaps;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (solid(x, y)) continue;
            const bool n = solid(x, y - 1);
            const bool s = solid(x, y + 1);
            const bool e = solid(x + 1, y);
            const bool west = solid(x - 1, y);
            if ((n && s && !e && !west) || (e && west && !n && !s)) {
                gaps.emplace_back(x, y);
                barriers.set(x, y, 1);
            }
        }
    }

    Topology topo;
    topo.width = w;
    topo.height = h;
    topo.label.assign(static_cast<std::size_t>(w) * h, -1);

    constexpr int kDx[4] = {1, -1, 0, 0};
    constexpr int kDy[4] = {0, 0, 1, -1};
    std::vector<int> stack;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const std::size_t idx = static_cast<std::size_t>(y) * w + x;
            if (barriers.get(x, y) || topo.label[idx] >= 0) continue;
            const int rid = static_cast<int>(topo.rooms.size());
            int count = 0;
            bool touchesEdge = false;
            double sumX = 0.0, sumY = 0.0;
            stack.clear();
            stack.push_back(static_cast<int>(idx));
            topo.label[idx] = rid;
            while (!stack.empty()) {
                const int cur = stack.back();
                stack.pop_back();
                const int cx = cur % w;
                const int cy = cur / w;
                ++count;
                sumX += cx;
                sumY += cy;
                if (cx == 0 || cy == 0 || cx + 1 == w || cy + 1 == h) touchesEdge = true;
                for (int d = 0; d < 4; ++d) {
                    const int nx = cx + kDx[d];
                    const int ny = cy + kDy[d];
                    if (nx < 0 || ny < 0 || nx >= w || ny >= h || barriers.get(nx, ny)) continue;
                    const std::size_t nIdx = static_cast<std::size_t>(ny) * w + nx;
                    if (topo.label[nIdx] >= 0) continue;
                    topo.label[nIdx] = rid;
                    stack.push_back(static_cast<int>(nIdx));
                }
            }
            topo.rooms.push_back(
                Room{rid, count, touchesEdge, static_cast<float>(sumX / count), static_cast<float>(sumY / count)});
        }
    }

    std::set<std::pair<int, int>> edges;
    for (const auto& [x, y] : gaps) {
        const bool vertical = solid(x, y - 1) && solid(x, y + 1);
        const int a = vertical ? topo.labelAt(x - 1, y) : topo.labelAt(x, y - 1);
        const int b = vertical ? topo.labelAt(x + 1, y) : topo.labelAt(x, y + 1);
        if (a >= 0 && b >= 0 && a != b) {
            const bool ext = topo.rooms[a].isOutside || topo.rooms[b].isOutside;
            topo.doorways.push_back(Doorway{x, y, a, b, ext});
            edges.insert(std::minmax(a, b));
        } else {
            ++topo.ambiguousGaps;
        }
    }
    topo.connections.assign(edges.begin(), edges.end());
    return topo;
}

inline Mask rasterizeWalls(const std::vector<Polyline>& walls, float gridSize, int pad = 1) {
    int hiX = 0, hiY = 0;
    for (const auto& poly : walls) {
        for (const auto& pt : poly) {
            hiX = std::max(hiX, static_cast<int>(std::lround(pt.x / gridSize)));
            hiY = std::max(hiY, static_cast<int>(std::lround(pt.y / gridSize)));
        }
    }
    Mask grid(hiX + 1 + 2 * pad, hiY + 1 + 2 * pad);
    for (const auto& poly : walls) {
        for (std::size_t i = 0; i + 1 < poly.size(); ++i) {
            int x = static_cast<int>(std::lround(poly[i].x / gridSize)) + pad;
            int y = static_cast<int>(std::lround(poly[i].y / gridSize)) + pad;
            const int tx = static_cast<int>(std::lround(poly[i + 1].x / gridSize)) + pad;
            const int ty = static_cast<int>(std::lround(poly[i + 1].y / gridSize)) + pad;
            const int dx = std::abs(tx - x);
            const int dy = -std::abs(ty - y);
            const int sx = x < tx ? 1 : -1;
            const int sy = y < ty ? 1 : -1;
            int err = dx + dy;
            for (;;) {
                grid.set(x, y, 1);
                if (x == tx && y == ty) break;
                const int e2 = 2 * err;
                if (e2 >= dy) { err += dy; x += sx; }
                if (e2 <= dx) { err += dx; y += sy; }
            }
        }
    }
    return grid;
}

inline Topology buildTopology(const std::vector<Polyline>& walls, float gridSize, int pad = 1) {
    return buildTopologyFromGrid(rasterizeWalls(walls, gridSize, pad));
}

} // namespace IKore::cv
