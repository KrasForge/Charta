#pragma once

#include "core/ecs/ECS.h"
#include "core/ecs/components/Components.h"
#include "ui/EntityInspector.h"

#include <cstdint>
#include <vector>

namespace IKore {

inline EntityInspector::EntityId packEntity(ecs::Entity e) noexcept {
    return (static_cast<std::uint64_t>(e.generation) << 32) | static_cast<std::uint64_t>(e.index);
}

inline ecs::Entity unpackEntity(EntityInspector::EntityId id) noexcept {
    return {static_cast<std::uint32_t>(id & 0xFFFFFFFFu), static_cast<std::uint32_t>(id >> 32)};
}

namespace charta_internal {

template <typename Comp>
inline Property bindVec3(const char* label, ecs::Registry& reg, ecs::Entity ent, ecs::Vec3 Comp::*field) {
    return propFloat3(
        label,
        [&reg, ent, field] {
            const auto& v = reg.get<Comp>(ent).*field;
            return Vec3f{v.x, v.y, v.z};
        },
        [&reg, ent, field](Vec3f v) { reg.get<Comp>(ent).*field = {v.x, v.y, v.z}; });
}

template <typename Comp>
inline Property bindFloat(const char* label, ecs::Registry& reg, ecs::Entity ent, float Comp::*field,
                          float speed = 0.05f, float lo = 0.0f, float hi = 0.0f) {
    return propFloat(
        label, [&reg, ent, field] { return reg.get<Comp>(ent).*field; },
        [&reg, ent, field](float val) { reg.get<Comp>(ent).*field = val; }, speed, lo, hi);
}

template <typename Comp>
inline Property bindBool(const char* label, ecs::Registry& reg, ecs::Entity ent, bool Comp::*field) {
    return propBool(
        label, [&reg, ent, field] { return reg.get<Comp>(ent).*field; },
        [&reg, ent, field](bool flag) { reg.get<Comp>(ent).*field = flag; });
}

} // namespace charta_internal

inline ComponentView reflectTransform(ecs::Registry& reg, ecs::Entity e) {
    return {"Transform",
            {
                charta_internal::bindVec3("position", reg, e, &ecs::Transform::position),
                charta_internal::bindVec3("rotation", reg, e, &ecs::Transform::rotation),
                charta_internal::bindVec3("scale", reg, e, &ecs::Transform::scale),
            }};
}

inline ComponentView reflectVelocity(ecs::Registry& reg, ecs::Entity e) {
    return {"Velocity",
            {
                charta_internal::bindVec3("linear", reg, e, &ecs::Velocity::linear),
                charta_internal::bindVec3("angular", reg, e, &ecs::Velocity::angular),
            }};
}

inline ComponentView reflectRigidBody(ecs::Registry& reg, ecs::Entity e) {
    return {"RigidBody",
            {
                charta_internal::bindVec3("acceleration", reg, e, &ecs::RigidBody::acceleration),
                charta_internal::bindFloat("mass", reg, e, &ecs::RigidBody::mass, 0.05f, 0.0f, 0.0f),
                charta_internal::bindFloat("damping", reg, e, &ecs::RigidBody::damping, 0.01f, 0.0f, 1.0f),
                charta_internal::bindBool("kinematic", reg, e, &ecs::RigidBody::kinematic),
            }};
}

inline ComponentView reflectAIAgent(ecs::Registry& reg, ecs::Entity e) {
    return {"AIAgent",
            {
                charta_internal::bindVec3("target", reg, e, &ecs::AIAgent::target),
                charta_internal::bindFloat("speed", reg, e, &ecs::AIAgent::speed, 0.05f, 0.0f, 0.0f),
                charta_internal::bindFloat("arriveRadius", reg, e, &ecs::AIAgent::arriveRadius, 0.01f, 0.0f, 0.0f),
                charta_internal::bindBool("active", reg, e, &ecs::AIAgent::active),
            }};
}

inline std::vector<ComponentView> reflectEntity(ecs::Registry& reg, ecs::Entity e) {
    std::vector<ComponentView> result;
    if (!reg.isValid(e)) return result;
    if (reg.has<ecs::Transform>(e)) result.push_back(reflectTransform(reg, e));
    if (reg.has<ecs::Velocity>(e)) result.push_back(reflectVelocity(reg, e));
    if (reg.has<ecs::RigidBody>(e)) result.push_back(reflectRigidBody(reg, e));
    if (reg.has<ecs::AIAgent>(e)) result.push_back(reflectAIAgent(reg, e));
    return result;
}

inline void installEcsBuilder(EntityInspector& inspector, ecs::Registry& reg) {
    inspector.setBuilder([&reg](EntityInspector::EntityId id) { return reflectEntity(reg, unpackEntity(id)); });
}

} // namespace IKore
