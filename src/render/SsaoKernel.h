#pragma once

#include "core/ecs/components/Components.h"
#include "core/sim/Simulation.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace IKore::render {

inline float ssaoScaleRamp(int i, int count) noexcept {
    if (count <= 0) return 0.1f;
    const float frac = static_cast<float>(i) / static_cast<float>(count);
    return 0.1f + 0.9f * (frac * frac);
}

inline std::vector<ecs::Vec3> generateSsaoKernel(int count, std::uint64_t seed = 1337) {
    std::vector<ecs::Vec3> samples;
    if (count <= 0) return samples;
    samples.reserve(static_cast<std::size_t>(count));
    sim::DeterministicRng rng(seed);
    for (int idx = 0; idx < count; ++idx) {
        // Draw x, y, z, then radial scale sequentially for deterministic RNG stream parity.
        const float sx = rng.nextFloat() * 2.0f - 1.0f;
        const float sy = rng.nextFloat() * 2.0f - 1.0f;
        const float sz = rng.nextFloat();
        const float radial = rng.nextFloat();
        ecs::Vec3 vec = ecs::Vec3{sx, sy, sz}.normalized();
        vec *= radial;
        vec *= ssaoScaleRamp(idx, count);
        samples.push_back(vec);
    }
    return samples;
}

inline std::vector<ecs::Vec3> generateSsaoNoise(std::uint64_t seed = 4242) {
    std::vector<ecs::Vec3> tiles;
    tiles.reserve(16);
    sim::DeterministicRng rng(seed);
    for (int idx = 0; idx < 16; ++idx) {
        const float nx = rng.nextFloat() * 2.0f - 1.0f;
        const float ny = rng.nextFloat() * 2.0f - 1.0f;
        tiles.push_back({nx, ny, 0.0f});
    }
    return tiles;
}

inline void ssaoNoiseScale(int width, int height, float& scaleX, float& scaleY) noexcept {
    scaleX = static_cast<float>(width) * 0.25f;
    scaleY = static_cast<float>(height) * 0.25f;
}

inline float smoothstep01(float edge0, float edge1, float x) noexcept {
    const float span = edge1 - edge0;
    const float t = std::clamp(span != 0.0f ? (x - edge0) / span : 0.0f, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float ssaoRangeCheck(float radius, float fragZ, float sampleViewZ) noexcept {
    const float dz = std::fabs(fragZ - sampleViewZ);
    return dz < 1e-9f ? 1.0f : smoothstep01(0.0f, 1.0f, radius / dz);
}

inline float ssaoSampleOcclusion(float sampleViewZ, float samplePosZ, float bias,
                                 float radius, float fragZ) noexcept {
    if (sampleViewZ < samplePosZ + bias) return 0.0f;
    return ssaoRangeCheck(radius, fragZ, sampleViewZ);
}

inline float ssaoResolve(float occlusionSum, int sampleCount) noexcept {
    if (sampleCount <= 0) return 1.0f;
    return 1.0f - occlusionSum / static_cast<float>(sampleCount);
}

inline float ssaoCombineWeight(float ao, float intensity) noexcept {
    return 1.0f + (ao - 1.0f) * std::clamp(intensity, 0.0f, 1.0f);
}

} // namespace IKore::render
