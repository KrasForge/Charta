#pragma once

#include "core/ecs/components/Components.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

namespace IKore::pick {

using Vec3 = ecs::Vec3;
using Id = std::uint64_t;

struct Ray {
    Vec3 origin{};
    Vec3 dir{};
};

struct Aabb {
    Vec3 min{};
    Vec3 max{};

    static Aabb fromCenterHalf(Vec3 center, Vec3 half) noexcept { return {center - half, center + half}; }
};

// Column-major 4x4 matrix matching OpenGL / glm storage order.
struct Mat4 {
    float m[16]{};

    static Mat4 identity() noexcept {
        Mat4 out{};
        out.m[0] = out.m[5] = out.m[10] = out.m[15] = 1.0f;
        return out;
    }
};

struct Pickable {
    Id id = 0;
    Aabb bounds{};
};

struct PickResult {
    bool hit = false;
    Id id = 0;
    float distance = 0.0f;
};

inline Vec3 unproject(const Mat4& invViewProj, float ndcX, float ndcY, float ndcZ) noexcept {
    const float* col = invViewProj.m;
    const float w = col[3] * ndcX + col[7] * ndcY + col[11] * ndcZ + col[15];
    const float scale = w != 0.0f ? 1.0f / w : 1.0f;
    return {
        (col[0] * ndcX + col[4] * ndcY + col[8] * ndcZ + col[12]) * scale,
        (col[1] * ndcX + col[5] * ndcY + col[9] * ndcZ + col[13]) * scale,
        (col[2] * ndcX + col[6] * ndcY + col[10] * ndcZ + col[14]) * scale,
    };
}

inline Ray screenToRay(float mouseX, float mouseY, float viewportW, float viewportH,
                       const Mat4& invViewProj) noexcept {
    const float nx = (2.0f * mouseX) / viewportW - 1.0f;
    const float ny = 1.0f - (2.0f * mouseY) / viewportH;
    const Vec3 pNear = unproject(invViewProj, nx, ny, -1.0f);
    const Vec3 pFar = unproject(invViewProj, nx, ny, 1.0f);
    return {pNear, (pFar - pNear).normalized()};
}

inline bool rayAabb(const Ray& ray, const Aabb& box, float& tHit) noexcept {
    float enter = 0.0f;
    float leave = std::numeric_limits<float>::max();
    const float orig[3] = {ray.origin.x, ray.origin.y, ray.origin.z};
    const float dir[3] = {ray.dir.x, ray.dir.y, ray.dir.z};
    const float bMin[3] = {box.min.x, box.min.y, box.min.z};
    const float bMax[3] = {box.max.x, box.max.y, box.max.z};

    for (int axis = 0; axis < 3; ++axis) {
        if (std::fabs(dir[axis]) < 1e-8f) {
            if (orig[axis] < bMin[axis] || orig[axis] > bMax[axis]) return false;
            continue;
        }
        const float invD = 1.0f / dir[axis];
        float lo = (bMin[axis] - orig[axis]) * invD;
        float hi = (bMax[axis] - orig[axis]) * invD;
        if (lo > hi) std::swap(lo, hi);
        enter = std::max(enter, lo);
        leave = std::min(leave, hi);
        if (enter > leave) return false;
    }
    tHit = enter;
    return true;
}

inline bool raySphere(const Ray& ray, Vec3 center, float radius, float& tHit) noexcept {
    const Vec3 delta = ray.origin - center;
    const float halfB = delta.x * ray.dir.x + delta.y * ray.dir.y + delta.z * ray.dir.z;
    const float c = delta.lengthSquared() - radius * radius;
    const float disc = halfB * halfB - c;
    if (disc < 0.0f) return false;
    const float root = std::sqrt(disc);
    float t = -halfB - root;
    if (t < 0.0f) t = -halfB + root;
    if (t < 0.0f) return false;
    tHit = t;
    return true;
}

inline PickResult pickNearest(const Ray& ray, const std::vector<Pickable>& items) noexcept {
    PickResult closest;
    float nearest = std::numeric_limits<float>::max();
    for (const auto& item : items) {
        float dist = 0.0f;
        if (rayAabb(ray, item.bounds, dist) && dist < nearest) {
            nearest = dist;
            closest = {true, item.id, dist};
        }
    }
    return closest;
}

inline bool sceneShouldReceiveMouse(bool imguiWantsMouse) noexcept { return !imguiWantsMouse; }

class Picker {
public:
    void update(const Ray& ray, const std::vector<Pickable>& items, bool pointerOverUI, bool clicked) noexcept {
        if (pointerOverUI) {
            hovered_ = false;
            hoverId_ = 0;
            return;
        }
        const PickResult res = pickNearest(ray, items);
        hovered_ = res.hit;
        hoverId_ = res.id;
        if (clicked) {
            selected_ = res.hit;
            selectedId_ = res.hit ? res.id : 0;
        }
    }

    bool hasHover() const noexcept { return hovered_; }
    Id hovered() const noexcept { return hoverId_; }
    bool hasSelection() const noexcept { return selected_; }
    Id selected() const noexcept { return selectedId_; }

    void select(Id id) noexcept {
        selected_ = true;
        selectedId_ = id;
    }

    void clearSelection() noexcept {
        selected_ = false;
        selectedId_ = 0;
    }

private:
    bool hovered_ = false;
    Id hoverId_ = 0;
    bool selected_ = false;
    Id selectedId_ = 0;
};

} // namespace IKore::pick
