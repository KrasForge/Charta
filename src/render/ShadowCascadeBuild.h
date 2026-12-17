#pragma once

#include "core/Picking.h"
#include "render/ShadowCascades.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace IKore::render {

// Column-major 4x4 matrix operations matching OpenGL / glm conventions.
namespace mat {

inline Mat4 mul(const Mat4& lhs, const Mat4& rhs) noexcept {
    Mat4 prod{};
    for (int col = 0; col < 4; ++col) {
        const float* rhsCol = rhs.m + col * 4;
        for (int row = 0; row < 4; ++row) {
            prod.m[col * 4 + row] = lhs.m[row] * rhsCol[0] + lhs.m[4 + row] * rhsCol[1] +
                                    lhs.m[8 + row] * rhsCol[2] + lhs.m[12 + row] * rhsCol[3];
        }
    }
    return prod;
}

inline Mat4 perspective(float fovyRad, float aspect, float nearZ, float farZ) noexcept {
    const float focal = 1.0f / std::tan(0.5f * fovyRad);
    const float ratio = std::fabs(aspect) > 1e-8f ? aspect : 1.0f;
    const float depthSpan = nearZ - farZ;

    Mat4 proj{};
    proj.m[0] = focal / ratio;
    proj.m[5] = focal;
    proj.m[10] = (farZ + nearZ) / depthSpan;
    proj.m[11] = -1.0f;
    proj.m[14] = (2.0f * farZ * nearZ) / depthSpan;
    return proj;
}

inline Mat4 lookAt(const Vec3& eye, const Vec3& center, const Vec3& up) noexcept {
    auto cross3 = [](const Vec3& a, const Vec3& b) noexcept {
        return Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    };
    auto dot3 = [](const Vec3& a, const Vec3& b) noexcept {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    };

    const Vec3 fwd = (center - eye).normalized();
    const Vec3 right = cross3(fwd, up).normalized();
    const Vec3 orthoUp = cross3(right, fwd);

    Mat4 view = Mat4::identity();
    view.m[0] = right.x;   view.m[4] = right.y;   view.m[8] = right.z;
    view.m[1] = orthoUp.x; view.m[5] = orthoUp.y; view.m[9] = orthoUp.z;
    view.m[2] = -fwd.x;    view.m[6] = -fwd.y;    view.m[10] = -fwd.z;
    view.m[12] = -dot3(right, eye);
    view.m[13] = -dot3(orthoUp, eye);
    view.m[14] = dot3(fwd, eye);
    return view;
}

inline Mat4 inverse(const Mat4& in) noexcept {
    double aug[4][8]{};
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) aug[row][col] = static_cast<double>(in.m[col * 4 + row]);
        aug[row][4 + row] = 1.0;
    }

    double absDet = 1.0;
    for (int col = 0; col < 4; ++col) {
        int pivot = col;
        double maxMag = std::fabs(aug[col][col]);
        for (int row = col + 1; row < 4; ++row) {
            const double mag = std::fabs(aug[row][col]);
            if (mag > maxMag) {
                maxMag = mag;
                pivot = row;
            }
        }
        if (maxMag < 1e-30) return Mat4::identity();
        absDet *= maxMag;
        if (pivot != col) {
            for (int k = col; k < 8; ++k) std::swap(aug[col][k], aug[pivot][k]);
        }
        const double invDiag = 1.0 / aug[col][col];
        for (int k = col; k < 8; ++k) aug[col][k] *= invDiag;
        for (int row = 0; row < 4; ++row) {
            if (row == col) continue;
            const double scale = aug[row][col];
            if (scale == 0.0) continue;
            for (int k = col; k < 8; ++k) aug[row][k] -= scale * aug[col][k];
        }
    }
    if (absDet < 1e-20) return Mat4::identity();

    Mat4 out{};
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) out.m[col * 4 + row] = static_cast<float>(aug[row][4 + col]);
    }
    return out;
}

} // namespace mat

struct Cascade {
    Mat4 lightMatrix{};
    float splitViewDepth = 0.0f;
};

inline std::vector<Cascade> buildCascades(const Mat4& camView, float fovyRad, float aspect,
                                          float nearZ, float farZ, const Vec3& lightDir,
                                          int count, float lambda, float zPadding = 10.0f) {
    const int n = std::max(count, 1);
    const Vec3 dir = lightDir.normalized();
    if (dir.lengthSquared() < 1e-12f) return {};

    const std::vector<float> splits = cascadeSplitDistances(nearZ, farZ, n, lambda);
    const Vec3 upAxis = std::fabs(dir.y) > 0.999f ? Vec3{0.0f, 0.0f, 1.0f} : Vec3{0.0f, 1.0f, 0.0f};

    std::vector<Cascade> result;
    result.reserve(static_cast<std::size_t>(n));
    for (int idx = 0; idx < n; ++idx) {
        const float zNear = splits[static_cast<std::size_t>(idx)];
        const float zFar = splits[static_cast<std::size_t>(idx) + 1u];

        const Mat4 sliceVP = mat::mul(mat::perspective(fovyRad, aspect, zNear, zFar), camView);
        const std::array<Vec3, 8> corners = frustumCornersWorld(mat::inverse(sliceVP));

        Vec3 centroid{};
        for (const Vec3& pt : corners) centroid += pt;
        centroid *= 0.125f;

        const Mat4 lightView = mat::lookAt(centroid - dir, centroid, upAxis);
        Aabb bounds = lightSpaceBounds(corners, lightView);
        bounds.min.z -= zPadding;
        bounds.max.z += zPadding;

        result.push_back(Cascade{mat::mul(orthoFromBounds(bounds), lightView), zFar});
    }
    return result;
}

} // namespace IKore::render
