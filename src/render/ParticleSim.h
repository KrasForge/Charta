#pragma once

#include "core/ecs/components/Components.h"

namespace IKore::render {

struct SimParticle {
    ecs::Vec3 position{};
    ecs::Vec3 velocity{};
    ecs::Vec3 acceleration{};
    float life = 0.0f;
    float startLife = 1.0f;
    float rotationAngle = 0.0f;
    float rotationSpeed = 0.0f;
};

inline bool simulateParticleStep(SimParticle& particle, float dt) noexcept {
    if (particle.life <= 0.0f) return false;
    particle.life -= particle.startLife > 0.0f ? (dt / particle.startLife) : 1.0f;
    if (particle.life <= 0.0f) {
        particle.life = 0.0f;
        return false;
    }
    particle.velocity += particle.acceleration * dt;
    particle.position += particle.velocity * dt;
    particle.rotationAngle += particle.rotationSpeed * dt;
    return true;
}

inline int simulateParticles(SimParticle* particles, int count, float dt) noexcept {
    int aliveCount = 0;
    for (int idx = 0; idx < count; ++idx) {
        aliveCount += simulateParticleStep(particles[idx], dt) ? 1 : 0;
    }
    return aliveCount;
}

} // namespace IKore::render
