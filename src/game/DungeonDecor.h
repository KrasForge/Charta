#pragma once

#include "core/ecs/Registry.h"
#include "game/DungeonRenderData.h"
#include "game/DungeonRuntime.h"

#include <string>

namespace IKore::game {

enum class MeshKind { Cube, Sphere, Pyramid, Prism, Disc, Diamond };

inline MeshKind meshKindForType(const std::string& type) noexcept {
    if (type == "player") return MeshKind::Sphere;
    if (type.rfind("enemy", 0) == 0 || type == "hazard" || type == "spike") return MeshKind::Pyramid;
    if (type == "coin" || type == "treasure" || type == "switch") return MeshKind::Disc;
    if (type == "exit" || type == "door") return MeshKind::Prism;
    if (type == "key") return MeshKind::Diamond;
    return MeshKind::Cube;
}

struct RenderKind {
    MeshKind kind = MeshKind::Cube;
    RenderColor color{};
    float size = 0.8f;
};

inline DungeonRuntime::DecorateFn meshDecorator(float actorSize = 0.8f) {
    return [actorSize](ecs::Registry& reg, ecs::Entity ent, const std::string& type) {
        reg.add<RenderKind>(ent, RenderKind{meshKindForType(type), renderColorForType(type), actorSize});
    };
}

} // namespace IKore::game
