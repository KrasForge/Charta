#pragma once

#include "core/ecs/components/Components.h"

#include <cmath>

namespace IKore::render {

using Vec3 = ecs::Vec3;

struct Vec2 {
    float x;
    float y;
};

struct TangentBasis {
    Vec3 tangent;
    Vec3 bitangent;
    bool valid;
};

inline float dot(const Vec3& a, const Vec3& b) noexcept {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline Vec3 cross(const Vec3& a, const Vec3& b) noexcept {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

inline TangentBasis computeTangentBasis(const Vec3& p0, const Vec3& p1, const Vec3& p2,
                                        const Vec2& uv0, const Vec2& uv1, const Vec2& uv2) noexcept {
    const Vec3 e1 = p1 - p0;
    const Vec3 e2 = p2 - p0;
    const float du1 = uv1.x - uv0.x;
    const float dv1 = uv1.y - uv0.y;
    const float du2 = uv2.x - uv0.x;
    const float dv2 = uv2.y - uv0.y;

    const float det = du1 * dv2 - du2 * dv1;
    if (std::fabs(det) < 1e-12f) {
        return {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, false};
    }
    const float invDet = 1.0f / det;
    return {(e1 * dv2 - e2 * dv1) * invDet, (e2 * du1 - e1 * du2) * invDet, true};
}

inline Vec3 orthonormalizeTangent(const Vec3& normal, const Vec3& tangent) noexcept {
    const Vec3 unitN = normal.normalized();
    return (tangent - unitN * dot(unitN, tangent)).normalized();
}

inline Vec3 computeBitangent(const Vec3& normal, const Vec3& tangent) noexcept {
    return cross(normal, tangent);
}

inline float bitangentSign(const Vec3& normal, const Vec3& tangent, const Vec3& bitangent) noexcept {
    return dot(cross(normal, tangent), bitangent) < 0.0f ? -1.0f : 1.0f;
}

inline Vec3 unpackNormal(const Vec3& rgb) noexcept {
    return {rgb.x * 2.0f - 1.0f, rgb.y * 2.0f - 1.0f, rgb.z * 2.0f - 1.0f};
}

inline Vec3 transformNormalToWorld(const Vec3& tangent, const Vec3& bitangent,
                                   const Vec3& normal, const Vec3& tangentNormal) noexcept {
    return (tangent * tangentNormal.x + bitangent * tangentNormal.y + normal * tangentNormal.z).normalized();
}

} // namespace IKore::render
