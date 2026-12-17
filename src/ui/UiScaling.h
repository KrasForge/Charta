#pragma once

#include <algorithm>

namespace IKore {

enum class AspectCategory { Tall, Standard, Wide, UltraWide };

struct UiScaleConfig {
    float referenceHeight = 1080.0f;
    float userScale = 1.0f;
    float minScale = 0.5f;
    float maxScale = 3.0f;
    bool autoResolutionScale = true;
};

inline float computeUiScale(const UiScaleConfig& cfg, float framebufferHeight, float dpiScale) noexcept {
    float eff = cfg.userScale * (dpiScale > 0.0f ? dpiScale : 1.0f);
    if (cfg.autoResolutionScale && cfg.referenceHeight > 0.0f && framebufferHeight > 0.0f) {
        eff *= framebufferHeight / cfg.referenceHeight;
    }
    return std::clamp(eff, cfg.minScale, cfg.maxScale);
}

inline float aspectRatio(float width, float height) noexcept {
    return height > 0.0f ? width / height : 0.0f;
}

inline AspectCategory classifyAspect(float width, float height) noexcept {
    const float ratio = aspectRatio(width, height);
    if (ratio < 1.0f) return AspectCategory::Tall;
    if (ratio < 1.55f) return AspectCategory::Standard;
    if (ratio < 2.0f) return AspectCategory::Wide;
    return AspectCategory::UltraWide;
}

inline const char* aspectCategoryName(AspectCategory category) noexcept {
    switch (category) {
        case AspectCategory::Tall: return "Tall";
        case AspectCategory::Standard: return "Standard";
        case AspectCategory::Wide: return "Wide";
        case AspectCategory::UltraWide: return "UltraWide";
    }
    return "Unknown";
}

} // namespace IKore
