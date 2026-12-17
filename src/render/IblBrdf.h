#pragma once

#include "render/PbrBrdf.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace IKore::render {

struct Vec2f {
    float x = 0.0f;
    float y = 0.0f;
};

struct Vec3f {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

inline float radicalInverseVdC(std::uint32_t bits) noexcept {
    constexpr std::uint32_t kRev4[16] = {0, 8, 4, 12, 2, 10, 6, 14, 1, 9, 5, 13, 3, 11, 7, 15};
    std::uint32_t reversed = 0u;
    for (int shift = 0; shift < 32; shift += 4) {
        reversed = (reversed << 4) | kRev4[(bits >> shift) & 0xFu];
    }
    return static_cast<float>(reversed) * 0x1p-32f;
}

inline Vec2f hammersley(std::uint32_t i, std::uint32_t n) noexcept {
    const float u = n > 0u ? static_cast<float>(i) / static_cast<float>(n) : 0.0f;
    return {u, radicalInverseVdC(i)};
}

// Tangent-space GGX half-vector around N = +Z.
inline Vec3f importanceSampleGGX(const Vec2f& xi, float roughness) noexcept {
    const float alpha = roughnessToAlpha(roughness);
    const float azimuth = 2.0f * kPi * xi.x;
    const float cosTheta = std::sqrt((1.0f - xi.y) / (1.0f + (alpha * alpha - 1.0f) * xi.y));
    const float sinTheta = std::sqrt(std::max(0.0f, 1.0f - cosTheta * cosTheta));
    return {std::cos(azimuth) * sinTheta, std::sin(azimuth) * sinTheta, cosTheta};
}

inline float geometrySmithIBL(float NdotV, float NdotL, float roughness) noexcept {
    const float k = roughnessToKIBL(roughness);
    return geometrySchlickGGX(NdotV, k) * geometrySchlickGGX(NdotL, k);
}

// Split-sum environment BRDF integration returning (F0 scale, F0 bias).
inline Vec2f integrateBrdfLut(float NdotV, float roughness, std::uint32_t sampleCount = 1024u) noexcept {
    const float nv = std::clamp(NdotV, 1.0e-4f, 1.0f);
    const float vx = std::sqrt(1.0f - nv * nv);
    const std::uint32_t samples = std::max(sampleCount, 1u);

    float accumScale = 0.0f;
    float accumBias = 0.0f;
    for (std::uint32_t idx = 0u; idx < samples; ++idx) {
        const Vec3f h = importanceSampleGGX(hammersley(idx, samples), roughness);
        const float vDotH = vx * h.x + nv * h.z;
        const float nDotL = 2.0f * vDotH * h.z - nv;
        if (nDotL <= 0.0f) continue;

        const float nDotH = std::max(h.z, 0.0f);
        const float vh = std::max(vDotH, 0.0f);
        const float g = geometrySmithIBL(nv, nDotL, roughness);
        const float weight = (g * vh) / (nDotH * nv + 1.0e-8f);
        const float fresnelTerm = std::pow(1.0f - vh, 5.0f);
        accumScale += (1.0f - fresnelTerm) * weight;
        accumBias += fresnelTerm * weight;
    }

    const float invSamples = 1.0f / static_cast<float>(samples);
    return {accumScale * invSamples, accumBias * invSamples};
}

inline float mipToRoughness(int mip, int maxMipLevel) noexcept {
    if (maxMipLevel <= 0) return 0.0f;
    return clamp01(static_cast<float>(mip) / static_cast<float>(maxMipLevel));
}

inline float roughnessToMip(float roughness, int maxMipLevel) noexcept {
    return maxMipLevel > 0 ? clamp01(roughness) * static_cast<float>(maxMipLevel) : 0.0f;
}

} // namespace IKore::render
