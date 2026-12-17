#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

namespace IKore::render {

struct Offset2D {
    float x;
    float y;
};

inline float shadowTexelSize(int resolution) noexcept {
    return resolution > 0 ? 1.0f / static_cast<float>(resolution) : 0.0f;
}

inline float shadowTest(float currentDepth, float closestDepth, float bias) noexcept {
    return (currentDepth - bias > closestDepth) ? 1.0f : 0.0f;
}

inline std::vector<Offset2D> pcfBoxOffsets(int kernelSize) {
    const int radius = std::max(kernelSize, 1) / 2;
    const int width = 2 * radius + 1;
    std::vector<Offset2D> taps;
    taps.reserve(static_cast<std::size_t>(width * width));
    for (int dx = -radius; dx <= radius; ++dx) {
        for (int dy = -radius; dy <= radius; ++dy) {
            taps.push_back({static_cast<float>(dx), static_cast<float>(dy)});
        }
    }
    return taps;
}

inline std::vector<Offset2D> poissonDiskOffsets() {
    static constexpr Offset2D kDisk[16] = {
        {-0.94201624f, -0.39906216f}, {0.94558609f, -0.76890725f}, {-0.09418410f, -0.92938870f}, {0.34495938f, 0.29387760f},
        {-0.91588581f, 0.45771432f}, {-0.81544232f, -0.87912464f}, {-0.38277543f, 0.27676845f}, {0.97484398f, 0.75648379f},
        {0.44323325f, -0.97511554f}, {0.53742981f, -0.47373420f}, {-0.26496911f, -0.41893023f}, {0.79197514f, 0.19090188f},
        {-0.24188840f, 0.99706507f}, {-0.81409955f, 0.91437590f}, {0.19984126f, 0.78641367f}, {0.14383161f, -0.14100790f},
    };
    return std::vector<Offset2D>(kDisk, kDisk + 16);
}

template <class SampleFn>
inline float pcfFilter(float u, float v, float currentDepth, float bias,
                       float texelSize, float softness,
                       const std::vector<Offset2D>& offsets, SampleFn sampleDepth) {
    if (offsets.empty()) return 0.0f;
    float occluded = 0.0f;
    for (const Offset2D& tap : offsets) {
        const float sampleU = u + (tap.x * texelSize) * softness;
        const float sampleV = v + (tap.y * texelSize) * softness;
        occluded += shadowTest(currentDepth, sampleDepth(sampleU, sampleV), bias);
    }
    return occluded / static_cast<float>(offsets.size());
}

} // namespace IKore::render
