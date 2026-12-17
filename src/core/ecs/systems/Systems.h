#pragma once

#include "core/ecs/Registry.h"
#include "core/ecs/View.h"
#include "core/ecs/components/Components.h"

#include <algorithm>

namespace IKore::ecs {

inline void physicsSystem(Registry& reg, float dt) {
    reg.view<Velocity, RigidBody>().each([dt](Entity, Velocity& vel, RigidBody& body) {
        if (body.kinematic) return;
        vel.linear += body.acceleration * dt;
        if (body.damping > 0.0f) {
            const float retain = std::max(0.0f, 1.0f - body.damping * dt);
            vel.linear *= retain;
            vel.angular *= retain;
        }
    });
}

inline void aiSteeringSystem(Registry& reg) {
    reg.view<Transform, Velocity, AIAgent>().each([](Entity, Transform& tf, Velocity& vel, AIAgent& agent) {
        if (!agent.active) {
            vel.linear = {};
            return;
        }
        const Vec3 delta = agent.target - tf.position;
        vel.linear = delta.length() > agent.arriveRadius ? delta.normalized() * agent.speed : Vec3{};
    });
}

inline void movementSystem(Registry& reg, float dt) {
    reg.view<Transform, Velocity>().each([dt](Entity, Transform& tf, Velocity& vel) {
        tf.position += vel.linear * dt;
        tf.rotation += vel.angular * dt;
    });
}

inline void stepSimulation(Registry& reg, float dt) {
    physicsSystem(reg, dt);
    aiSteeringSystem(reg);
    movementSystem(reg, dt);
}

} // namespace IKore::ecs
