#pragma once

#include "core/detail/MiniJson.h"
#include "game/DoodleScene.h"

#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace IKore::game {

namespace detail {

using Json = IKore::charta_internal::JsonValue;

inline bool parse(const std::string& text, Json& out) {
    return IKore::charta_internal::parseJson(text, out, true);
}

inline std::string fmtVec3(const ecs::Vec3& v) {
    return "[" + IKore::charta_internal::compactNum(v.x) + ", " + IKore::charta_internal::compactNum(v.y) + ", " +
           IKore::charta_internal::compactNum(v.z) + "]";
}

inline ecs::Vec3 readVec3(const Json& arr) noexcept {
    return {static_cast<float>(arr[0].asNum()), static_cast<float>(arr[1].asNum()),
            static_cast<float>(arr[2].asNum())};
}

} // namespace detail

inline std::string toLevelJson(const LevelSpec& spec) {
    std::string out = "{\n  \"format\": \"doodle-level\",\n  \"version\": 1,\n";
    out += "  \"wallHeight\": " + IKore::charta_internal::compactNum(spec.wallHeight) + ",\n";
    out += "  \"wallThickness\": " + IKore::charta_internal::compactNum(spec.wallThickness) + ",\n";
    out += "  \"walls\": [";
    for (std::size_t i = 0; i < spec.walls.size(); ++i) {
        if (i > 0) out.push_back(',');
        out += "\n    {\"polyline\": [";
        const auto& pts = spec.walls[i].polyline;
        for (std::size_t j = 0; j < pts.size(); ++j) {
            if (j > 0) out += ", ";
            out += "[" + IKore::charta_internal::compactNum(pts[j].x) + ", " +
                   IKore::charta_internal::compactNum(pts[j].z) + "]";
        }
        out += "]}";
    }
    out += spec.walls.empty() ? "]" : "\n  ]";
    out += ",\n  \"symbols\": [";
    for (std::size_t i = 0; i < spec.symbols.size(); ++i) {
        if (i > 0) out.push_back(',');
        const auto& s = spec.symbols[i];
        out += "\n    {\"type\": \"" + IKore::charta_internal::escapeJson(s.type) + "\", \"x\": " +
               IKore::charta_internal::compactNum(s.position.x) + ", \"z\": " +
               IKore::charta_internal::compactNum(s.position.z) + ", \"yaw\": " +
               IKore::charta_internal::compactNum(s.yaw) + "}";
    }
    out += spec.symbols.empty() ? "]" : "\n  ]";
    out += "\n}\n";
    return out;
}

inline bool hasValidLevelHeader(const std::string& text) {
    detail::Json root;
    return detail::parse(text, root) && root.isObj() &&
           root.at("format").asStr() == "doodle-level" && root.at("version").asNum() == 1.0;
}

inline bool fromLevelJson(const std::string& text, LevelSpec& out) {
    detail::Json root;
    if (!detail::parse(text, root) || !root.isObj()) return false;
    out = LevelSpec{};
    if (root.has("wallHeight")) out.wallHeight = static_cast<float>(root.at("wallHeight").asNum());
    if (root.has("wallThickness")) out.wallThickness = static_cast<float>(root.at("wallThickness").asNum());

    const auto& walls = root.at("walls");
    if (walls.isArr()) {
        for (std::size_t i = 0; i < walls.size(); ++i) {
            Wall w;
            const auto& poly = walls[i].at("polyline");
            if (poly.isArr()) {
                for (std::size_t j = 0; j < poly.size(); ++j) {
                    if (poly[j].isArr() && poly[j].size() >= 2) {
                        w.polyline.push_back({static_cast<float>(poly[j][0].asNum()), 0.0f,
                                              static_cast<float>(poly[j][1].asNum())});
                    }
                }
            }
            out.walls.push_back(std::move(w));
        }
    }

    const auto& syms = root.at("symbols");
    if (syms.isArr()) {
        for (std::size_t i = 0; i < syms.size(); ++i) {
            const auto& item = syms[i];
            out.symbols.push_back(Symbol{
                item.at("type").asStr(),
                {static_cast<float>(item.at("x").asNum()), 0.0f, static_cast<float>(item.at("z").asNum())},
                item.has("yaw") ? static_cast<float>(item.at("yaw").asNum()) : 0.0f,
            });
        }
    }
    return true;
}

inline std::string toSceneJson(const SceneDescription& scene) {
    std::string out = "{\n  \"format\": \"doodle-scene\",\n  \"version\": 1,\n";
    out += "  \"walls\": [";
    for (std::size_t i = 0; i < scene.wallBoxes.size(); ++i) {
        if (i > 0) out.push_back(',');
        const auto& b = scene.wallBoxes[i];
        out += "\n    {\"center\": " + detail::fmtVec3(b.center) + ", \"size\": " +
               detail::fmtVec3(b.size) + ", \"yaw\": " + IKore::charta_internal::compactNum(b.yaw) + "}";
    }
    out += scene.wallBoxes.empty() ? "]" : "\n  ]";
    out += ",\n  \"spawns\": [";
    for (std::size_t i = 0; i < scene.spawns.size(); ++i) {
        if (i > 0) out.push_back(',');
        const auto& s = scene.spawns[i];
        out += "\n    {\"type\": \"" + IKore::charta_internal::escapeJson(s.type) + "\", \"position\": " +
               detail::fmtVec3(s.position) + ", \"yaw\": " + IKore::charta_internal::compactNum(s.yaw) + "}";
    }
    out += scene.spawns.empty() ? "]" : "\n  ]";
    out += "\n}\n";
    return out;
}

inline bool fromSceneJson(const std::string& text, SceneDescription& out) {
    detail::Json root;
    if (!detail::parse(text, root) || !root.isObj()) return false;
    out = SceneDescription{};

    const auto& walls = root.at("walls");
    if (walls.isArr()) {
        for (std::size_t i = 0; i < walls.size(); ++i) {
            const auto& w = walls[i];
            out.wallBoxes.push_back(world::Box{
                detail::readVec3(w.at("center")),
                detail::readVec3(w.at("size")),
                static_cast<float>(w.at("yaw").asNum()),
            });
        }
    }

    const auto& spawns = root.at("spawns");
    if (spawns.isArr()) {
        for (std::size_t i = 0; i < spawns.size(); ++i) {
            const auto& s = spawns[i];
            out.spawns.push_back(EntitySpawn{
                s.at("type").asStr(),
                detail::readVec3(s.at("position")),
                static_cast<float>(s.at("yaw").asNum()),
            });
        }
    }
    return true;
}

} // namespace IKore::game
