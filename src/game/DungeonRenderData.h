#pragma once

#include "core/ecs/Registry.h"
#include "core/ecs/View.h"
#include "core/ecs/components/Components.h"
#include "game/DungeonGame.h"

#include <algorithm>
#include <string>
#include <vector>

namespace IKore::game {

struct RenderColor {
    float r = 0.8f;
    float g = 0.8f;
    float b = 0.8f;
};

struct RenderInstance {
    ecs::Vec3 position{};
    ecs::Vec3 size{};
    RenderColor color{};
    std::string type;
};

struct RenderStyle {
    float actorSize = 0.8f;
    RenderColor wall{0.50f, 0.50f, 0.55f};
};

inline RenderColor renderColorForType(const std::string& type) noexcept {
    if (type == "player") return {0.20f, 0.80f, 0.35f};
    if (type.rfind("enemy", 0) == 0) return {0.85f, 0.20f, 0.20f};
    if (type == "coin" || type == "treasure") return {0.92f, 0.85f, 0.20f};
    if (type == "exit" || type == "door") return {0.25f, 0.45f, 0.92f};
    if (type == "key") return {0.95f, 0.80f, 0.20f};
    if (type == "lockeddoor" || type == "lock") return {0.60f, 0.40f, 0.20f};
    if (type == "switch") return {0.40f, 0.85f, 0.90f};
    if (type == "toggle" || type == "togglewall") return {0.55f, 0.55f, 0.62f};
    if (type == "hazard" || type == "spike") return {0.90f, 0.30f, 0.10f};
    return {0.80f, 0.80f, 0.80f};
}

inline std::vector<RenderInstance> buildRenderList(ecs::Registry& reg, const DungeonGame& game,
                                                   const RenderStyle& style = {}) {
    std::vector<RenderInstance> list;
    const ecs::Vec3 unit{style.actorSize, style.actorSize, style.actorSize};

    for (const auto& w : game.walls) list.push_back({w.center, w.size, style.wall, "wall"});
    for (const auto& d : game.lockedDoors) {
        if (!d.open) list.push_back({d.box.center, d.box.size, renderColorForType("lockeddoor"), "lockeddoor"});
    }
    for (const auto& tw : game.toggleWalls) {
        if (tw.solid) list.push_back({tw.box.center, tw.box.size, renderColorForType("togglewall"), "togglewall"});
    }
    for (const auto& k : game.keys) {
        if (!k.collected) list.push_back({k.position, unit, renderColorForType("key"), "key"});
    }
    for (const auto& sw : game.switches) list.push_back({sw.position, unit, renderColorForType("switch"), "switch"});
    for (const auto& hz : game.hazards) list.push_back({hz.position, unit, renderColorForType("hazard"), "hazard"});

    reg.view<ecs::Transform, SpawnTag>().each([&](ecs::Entity, ecs::Transform& tr, SpawnTag& tag) {
        list.push_back({tr.position, unit, renderColorForType(tag.type), tag.type});
    });
    return list;
}

inline int countRenderType(const std::vector<RenderInstance>& list, const std::string& type) noexcept {
    return static_cast<int>(std::count_if(list.begin(), list.end(),
                                          [&](const RenderInstance& inst) { return inst.type == type; }));
}

} // namespace IKore::game
