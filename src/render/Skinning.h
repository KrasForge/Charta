#pragma once

#include "core/Picking.h"

#include <cmath>

namespace IKore::render::skin {

using Vec3 = ecs::Vec3;
using Mat4 = pick::Mat4;

inline constexpr int kMaxInfluences = 4;

inline Vec3 transformDirection(const Mat4& m, const Vec3& dir) noexcept {
    return {
        m.m[0] * dir.x + m.m[4] * dir.y + m.m[8] * dir.z,
        m.m[1] * dir.x + m.m[5] * dir.y + m.m[9] * dir.z,
        m.m[2] * dir.x + m.m[6] * dir.y + m.m[10] * dir.z,
    };
}

inline Vec3 transformPoint(const Mat4& m, const Vec3& pt) noexcept {
    return transformDirection(m, pt) + Vec3{m.m[12], m.m[13], m.m[14]};
}

inline void normalizeInfluenceWeights(float weights[kMaxInfluences]) noexcept {
    float total = 0.0f;
    for (int idx = 0; idx < kMaxInfluences; ++idx) {
        if (weights[idx] > 0.0f) {
            total += weights[idx];
        } else {
            weights[idx] = 0.0f;
        }
    }
    if (total <= 0.0f) {
        weights[0] = 1.0f;
        return;
    }
    const float invTotal = 1.0f / total;
    for (int idx = 0; idx < kMaxInfluences; ++idx) weights[idx] *= invTotal;
}

template <typename TransformFn>
inline bool blendInfluences(const Mat4* palette, int paletteCount,
                            const int boneIds[kMaxInfluences],
                            const float weights[kMaxInfluences],
                            const Vec3& input, TransformFn&& xform, Vec3& out) noexcept {
    Vec3 accum{};
    float weightSum = 0.0f;
    if (palette != nullptr && paletteCount > 0) {
        for (int idx = 0; idx < kMaxInfluences; ++idx) {
            const int bone = boneIds[idx];
            const float w = weights[idx];
            if (bone < 0 || bone >= paletteCount || w <= 0.0f) continue;
            accum += xform(palette[bone], input) * w;
            weightSum += w;
        }
    }
    if (weightSum <= 0.0f) return false;
    out = accum;
    return true;
}

inline Vec3 skinPosition(const Mat4* palette, int paletteCount,
                         const int boneIds[kMaxInfluences],
                         const float weights[kMaxInfluences], const Vec3& position) noexcept {
    Vec3 blended{};
    return blendInfluences(palette, paletteCount, boneIds, weights, position, transformPoint, blended)
               ? blended
               : position;
}

inline Vec3 skinDirection(const Mat4* palette, int paletteCount,
                          const int boneIds[kMaxInfluences],
                          const float weights[kMaxInfluences], const Vec3& direction) noexcept {
    Vec3 blended{};
    const Vec3 result =
        blendInfluences(palette, paletteCount, boneIds, weights, direction, transformDirection, blended)
            ? blended
            : direction;
    return result.normalized();
}

inline Vec3 rootMotionTranslationDelta(const Vec3& previous, const Vec3& current) noexcept {
    return current - previous;
}

inline Vec3 rootMotionTranslationDeltaLooped(const Vec3& previous, const Vec3& current,
                                             const Vec3& clipStart, const Vec3& clipEnd) noexcept {
    return (clipEnd - previous) + (current - clipStart);
}

} // namespace IKore::render::skin
