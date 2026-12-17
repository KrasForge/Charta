#pragma once

#include <algorithm>

namespace IKore::render {

inline int particlesToEmit(float emissionRate, float dt, float& remainder) noexcept {
    const float raw = std::max(emissionRate * dt + remainder, 0.0f);
    const int count = static_cast<int>(raw);
    remainder = raw - static_cast<float>(count);
    return count;
}

inline bool emissionFinished(bool looping, float emissionTimer, float startLife) noexcept {
    return !looping && emissionTimer > startLife;
}

inline float estimateActiveParticles(float currentActive, int emitted, float dt,
                                     float startLife, int maxParticles) noexcept {
    const float decayed = startLife > 0.0f ? currentActive * (dt / startLife) : 0.0f;
    const float updated = std::max(currentActive + static_cast<float>(emitted) - decayed, 0.0f);
    return std::min(updated, static_cast<float>(maxParticles));
}

} // namespace IKore::render
