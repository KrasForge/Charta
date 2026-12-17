#pragma once

#include "core/ecs/Registry.h"
#include "core/ecs/components/Components.h"
#include "world/SvgFloorPlanImporter.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace IKore::game {

struct Wall {
    std::vector<ecs::Vec3> polyline;
};

struct Symbol {
    std::string type;
    ecs::Vec3 position{};
    float yaw = 0.0f;
};

struct LevelSpec {
    std::vector<Wall> walls;
    std::vector<Symbol> symbols;
    float wallHeight = 3.0f;
    float wallThickness = 0.2f;
};

struct MeshVertex {
    ecs::Vec3 position{};
    ecs::Vec3 normal{};
};

struct Mesh {
    std::vector<MeshVertex> vertices;
    std::vector<std::uint32_t> indices;
};

struct EntitySpawn {
    std::string type;
    ecs::Vec3 position{};
    float yaw = 0.0f;
};

struct SpawnTag {
    std::string type;
};

struct SceneDescription {
    Mesh wallMesh;
    std::vector<world::Box> wallBoxes;
    std::vector<EntitySpawn> spawns;
};

namespace detail {

inline void addBoxMesh(Mesh& mesh, const world::Box& box) {
    const float hx = box.size.x * 0.5f;
    const float hy = box.size.y * 0.5f;
    const float hz = box.size.z * 0.5f;
    const float cs = std::cos(box.yaw);
    const float sn = std::sin(box.yaw);

    const auto xform = [&](float lx, float ly, float lz) -> ecs::Vec3 {
        return {box.center.x + lx * cs - lz * sn, box.center.y + ly, box.center.z + lx * sn + lz * cs};
    };

    struct QuadDef {
        signed char nx, ny, nz;
        signed char v[4][3];
    };
    static constexpr QuadDef kFaces[6] = {
        {1, 0, 0, {{1, -1, -1}, {1, 1, -1}, {1, 1, 1}, {1, -1, 1}}},
        {-1, 0, 0, {{-1, -1, 1}, {-1, 1, 1}, {-1, 1, -1}, {-1, -1, -1}}},
        {0, 0, 1, {{-1, -1, 1}, {-1, 1, 1}, {1, 1, 1}, {1, -1, 1}}},
        {0, 0, -1, {{1, -1, -1}, {1, 1, -1}, {-1, 1, -1}, {-1, -1, -1}}},
        {0, 1, 0, {{-1, 1, -1}, {-1, 1, 1}, {1, 1, 1}, {1, 1, -1}}},
        {0, -1, 0, {{-1, -1, 1}, {-1, -1, -1}, {1, -1, -1}, {1, -1, 1}}},
    };

    for (const auto& f : kFaces) {
        const ecs::Vec3 n{f.nx * cs - f.nz * sn, static_cast<float>(f.ny), f.nx * sn + f.nz * cs};
        const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
        for (int k = 0; k < 4; ++k) {
            mesh.vertices.push_back(MeshVertex{xform(f.v[k][0] * hx, f.v[k][1] * hy, f.v[k][2] * hz), n});
        }
        const std::uint32_t tris[6] = {0, 1, 2, 0, 2, 3};
        for (std::uint32_t off : tris) mesh.indices.push_back(base + off);
    }
}

inline void appendBox(Mesh& mesh, const ecs::Vec3& center, float sx, float sy, float sz, float yaw) {
    addBoxMesh(mesh, world::Box{center, {sx, sy, sz}, yaw});
}

} // namespace detail

inline SceneDescription convert(const LevelSpec& spec) {
    SceneDescription scene;
    const float h = spec.wallHeight > 0.0f ? spec.wallHeight : 1.0f;
    const float thick = spec.wallThickness > 0.0f ? spec.wallThickness : 0.1f;

    for (const auto& wall : spec.walls) {
        for (std::size_t i = 0; i + 1 < wall.polyline.size(); ++i) {
            const ecs::Vec3& p0 = wall.polyline[i];
            const ecs::Vec3& p1 = wall.polyline[i + 1];
            const float dx = p1.x - p0.x;
            const float dz = p1.z - p0.z;
            const float len = std::sqrt(dx * dx + dz * dz);
            if (len < 1e-6f) continue;

            world::Box box;
            box.center = {(p0.x + p1.x) * 0.5f, h * 0.5f, (p0.z + p1.z) * 0.5f};
            box.size = {len, h, thick};
            box.yaw = std::atan2(dz, dx);
            scene.wallBoxes.push_back(box);
            detail::addBoxMesh(scene.wallMesh, box);
        }
    }

    scene.spawns.reserve(spec.symbols.size());
    for (const auto& sym : spec.symbols) {
        scene.spawns.push_back(EntitySpawn{sym.type, sym.position, sym.yaw});
    }
    return scene;
}

inline std::size_t emitToRegistry(const SceneDescription& scene, ecs::Registry& reg) {
    world::FloorPlan fp;
    fp.walls = scene.wallBoxes;
    fp.hasFloor = false;
    std::size_t total = world::emitToRegistry(fp, reg);

    for (const auto& sp : scene.spawns) {
        const ecs::Entity e = reg.create();
        reg.add<ecs::Transform>(e, ecs::Transform{sp.position, {0.0f, sp.yaw, 0.0f}, {1.0f, 1.0f, 1.0f}});
        reg.add<SpawnTag>(e, SpawnTag{sp.type});
        ++total;
    }
    return total;
}

} // namespace IKore::game
