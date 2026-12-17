#pragma once

#include "core/ecs/components/Components.h"
#include "render/PbrBrdf.h"

#include <algorithm>
#include <cmath>

namespace IKore::render {

struct PbrMaterial {
    bool enabled = false;
    ecs::Vec3 albedo{1.0f, 1.0f, 1.0f};
    float metallic = 0.0f;
    float roughness = 0.5f;
    float ao = 1.0f;
};

// glTF metallic-roughness packing: roughness in G, metallic in B.
inline PbrMaterial resolvePbrInputs(const PbrMaterial& factors, const ecs::Vec3& albedoTexel,
                                    float mrGreenRoughness, float mrBlueMetallic, float aoTexel) noexcept {
    return PbrMaterial{
        factors.enabled,
        {factors.albedo.x * albedoTexel.x, factors.albedo.y * albedoTexel.y, factors.albedo.z * albedoTexel.z},
        factors.metallic * mrBlueMetallic,
        factors.roughness * mrGreenRoughness,
        factors.ao * aoTexel,
    };
}

inline ecs::Vec3 evaluateDirectionalPbr(const ecs::Vec3& normal, const ecs::Vec3& viewDir,
                                        const ecs::Vec3& lightDir, const ecs::Vec3& radiance,
                                        const PbrMaterial& material) noexcept {
    auto dotProd = [](const ecs::Vec3& u, const ecs::Vec3& v) noexcept {
        return u.x * v.x + u.y * v.y + u.z * v.z;
    };

    const ecs::Vec3 n = normal.normalized();
    const ecs::Vec3 v = viewDir.normalized();
    const ecs::Vec3 l = lightDir.normalized();
    const float nDotL = std::max(dotProd(n, l), 0.0f);
    if (nDotL <= 0.0f) return {};

    const ecs::Vec3 h = (v + l).normalized();
    const float nDotV = std::max(dotProd(n, v), 0.0f);
    const float nDotH = std::max(dotProd(n, h), 0.0f);
    const float vDotH = std::max(dotProd(v, h), 0.0f);

    const float dgOverDenom =
        (distributionGGX(nDotH, material.roughness) * geometrySmith(nDotV, nDotL, material.roughness)) /
        (4.0f * nDotV * nDotL + 1.0e-4f);
    const float dielectricShare = (1.0f - material.metallic) / kPi;

    auto shadeChannel = [&](float baseAlbedo, float lightIntensity) noexcept {
        const float f0 = 0.04f + (baseAlbedo - 0.04f) * material.metallic;
        const float fresnel = fresnelSchlick(vDotH, f0);
        const float diff = (1.0f - fresnel) * dielectricShare * baseAlbedo;
        const float spec = dgOverDenom * fresnel;
        return (diff + spec) * lightIntensity * nDotL;
    };

    return {
        shadeChannel(material.albedo.x, radiance.x),
        shadeChannel(material.albedo.y, radiance.y),
        shadeChannel(material.albedo.z, radiance.z),
    };
}

} // namespace IKore::render
