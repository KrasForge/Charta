#pragma once

#include "core/Picking.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace IKore::render {

using Vec3 = ecs::Vec3;
using Mat4 = pick::Mat4;

struct Aabb {
    Vec3 min;
    Vec3 max;
};

// Practical split scheme blending uniform (lambda=0) and logarithmic (lambda=1) splits.
inline std::vector<float> cascadeSplitDistances(float nearZ, float farZ, int count, float lambda) {
    const int n = std::max(count, 1);
    const float blend = std::clamp(lambda, 0.0f, 1.0f);
    const float clampedNear = std::max(nearZ, 1e-6f);
    const float span = farZ - clampedNear;
    const float ratio = farZ / clampedNear;

    std::vector<float> bounds(static_cast<std::size_t>(n) + 1u);
    bounds.front() = nearZ;
    bounds.back() = farZ;
    for (int i = 1; i < n; ++i) {
        const float frac = static_cast<float>(i) / static_cast<float>(n);
        const float logarithmic = clampedNear * std::pow(ratio, frac);
        const float uniform = clampedNear + span * frac;
        bounds[static_cast<std::size_t>(i)] = uniform + blend * (logarithmic - uniform);
    }
    return bounds;
}

inline int selectCascade(float viewDepth, const std::vector<float>& boundaries) noexcept {
    if (boundaries.size() < 2) return 0;
    const int n = static_cast<int>(boundaries.size()) - 1;
    for (int idx = 0; idx < n; ++idx) {
        if (viewDepth <= boundaries[static_cast<std::size_t>(idx) + 1u]) return idx;
    }
    return n - 1;
}

inline std::array<Vec3, 8> frustumCornersWorld(const Mat4& invViewProj) noexcept {
    std::array<Vec3, 8> out{};
    for (int mask = 0; mask < 8; ++mask) {
        const float nx = (mask & 4) ? 1.0f : -1.0f;
        const float ny = (mask & 2) ? 1.0f : -1.0f;
        const float nz = (mask & 1) ? 1.0f : -1.0f;
        out[static_cast<std::size_t>(mask)] = pick::unproject(invViewProj, nx, ny, nz);
    }
    return out;
}

inline Aabb lightSpaceBounds(const std::array<Vec3, 8>& corners, const Mat4& lightView) noexcept {
    const Vec3 first = pick::unproject(lightView, corners[0].x, corners[0].y, corners[0].z);
    Aabb box{first, first};
    for (std::size_t idx = 1; idx < corners.size(); ++idx) {
        const Vec3 p = pick::unproject(lightView, corners[idx].x, corners[idx].y, corners[idx].z);
        box.min.x = std::min(box.min.x, p.x);
        box.min.y = std::min(box.min.y, p.y);
        box.min.z = std::min(box.min.z, p.z);
        box.max.x = std::max(box.max.x, p.x);
        box.max.y = std::max(box.max.y, p.y);
        box.max.z = std::max(box.max.z, p.z);
    }
    return box;
}

inline Mat4 orthoFromBounds(const Aabb& box) noexcept {
    auto safeExtent = [](float hi, float lo) noexcept {
        const float diff = hi - lo;
        return std::fabs(diff) < 1e-8f ? 1.0f : diff;
    };
    const float dx = safeExtent(box.max.x, box.min.x);
    const float dy = safeExtent(box.max.y, box.min.y);
    const float dz = safeExtent(box.max.z, box.min.z);

    Mat4 out{};
    out.m[0] = 2.0f / dx;
    out.m[5] = 2.0f / dy;
    out.m[10] = 2.0f / dz;
    out.m[12] = -(box.max.x + box.min.x) / dx;
    out.m[13] = -(box.max.y + box.min.y) / dy;
    out.m[14] = -(box.max.z + box.min.z) / dz;
    out.m[15] = 1.0f;
    return out;
}

} // namespace IKore::render
