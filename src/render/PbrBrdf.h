#pragma once

#include <algorithm>
#include <cmath>

namespace IKore::render {

inline constexpr float kPi = 3.14159265358979323846f;

inline float clamp01(float value) noexcept { return std::clamp(value, 0.0f, 1.0f); }

// Floor at 1e-3 avoids the mirror-roughness singularity in GGX D.
inline float clampRoughness(float roughness) noexcept { return std::clamp(roughness, 1.0e-3f, 1.0f); }

inline float roughnessToAlpha(float roughness) noexcept {
    const float clamped = clampRoughness(roughness);
    return clamped * clamped;
}

inline float distributionGGX(float NdotH, float roughness) noexcept {
    const float alpha = roughnessToAlpha(roughness);
    const float alphaSq = alpha * alpha;
    const float cosH = clamp01(NdotH);
    const float cosH2 = cosH * cosH;
    const float term = cosH2 * alphaSq + (1.0f - cosH2);
    return alphaSq / (kPi * term * term);
}

inline float geometrySchlickGGX(float NdotX, float k) noexcept {
    const float ndx = clamp01(NdotX);
    const float denom = ndx * (1.0f - k) + k;
    return denom > 0.0f ? ndx / denom : 0.0f;
}

inline float roughnessToKDirect(float roughness) noexcept {
    const float r = clamp01(roughness) + 1.0f;
    return (r * r) * 0.125f;
}

inline float roughnessToKIBL(float roughness) noexcept {
    const float r = clamp01(roughness);
    return 0.5f * r * r;
}

inline float geometrySmith(float NdotV, float NdotL, float roughness) noexcept {
    const float k = roughnessToKDirect(roughness);
    return geometrySchlickGGX(NdotV, k) * geometrySchlickGGX(NdotL, k);
}

inline float fresnelSchlick(float cosTheta, float f0) noexcept {
    const float oneMinus = 1.0f - clamp01(cosTheta);
    const float sq = oneMinus * oneMinus;
    return f0 + (1.0f - f0) * (sq * sq * oneMinus);
}

inline float fresnelF0FromIor(float ior) noexcept {
    const float ratio = (ior - 1.0f) / (ior + 1.0f);
    return ratio * ratio;
}

inline float srgbToLinear(float channel) noexcept {
    return channel <= 0.04045f ? channel / 12.92f : std::pow((channel + 0.055f) / 1.055f, 2.4f);
}

inline float linearToSrgb(float channel) noexcept {
    return channel <= 0.0031308f ? channel * 12.92f : 1.055f * std::pow(channel, 1.0f / 2.4f) - 0.055f;
}

} // namespace IKore::render
