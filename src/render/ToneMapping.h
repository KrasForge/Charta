#pragma once

#include "core/ecs/components/Components.h"
#include "render/PbrBrdf.h"

#include <algorithm>
#include <cmath>

namespace IKore::render {

inline float acesFilmic(float x) noexcept {
    const float v = std::max(x, 0.0f);
    return clamp01((v * (2.51f * v + 0.03f)) / (v * (2.43f * v + 0.59f) + 0.14f));
}

inline float applyExposure(float linearHdr, float exposure) noexcept { return linearHdr * exposure; }

inline float resolveChannel(float linearHdr, float exposure) noexcept {
    return std::pow(acesFilmic(applyExposure(linearHdr, exposure)), 1.0f / 2.2f);
}

inline ecs::Vec3 resolveColor(const ecs::Vec3& linearHdr, float exposure) noexcept {
    return {
        resolveChannel(linearHdr.x, exposure),
        resolveChannel(linearHdr.y, exposure),
        resolveChannel(linearHdr.z, exposure),
    };
}

} // namespace IKore::render
