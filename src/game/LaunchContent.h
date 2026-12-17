#pragma once

#include "game/DungeonGame.h"
#include "game/Solver.h"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

namespace IKore::charta_internal {

struct LaunchWallSpec {
    float cx, cz, sx, sz;
};

struct LaunchSpawnSpec {
    const char* kind;
    float x, z;
};

inline game::SceneDescription buildLaunchScene(std::initializer_list<LaunchWallSpec> walls,
                                               std::initializer_list<LaunchSpawnSpec> spawns) {
    game::SceneDescription desc;
    desc.wallBoxes.reserve(walls.size());
    for (const auto& w : walls) desc.wallBoxes.push_back({{w.cx, 0.0f, w.cz}, {w.sx, 3.0f, w.sz}, 0.0f});
    desc.spawns.reserve(spawns.size());
    for (const auto& s : spawns) desc.spawns.push_back({s.kind, {s.x, 0.0f, s.z}, 0.0f});
    return desc;
}

} // namespace IKore::charta_internal

namespace IKore::game {

namespace content {

inline void wall(SceneDescription& scene, float cx, float cz, float sx, float sz) {
    scene.wallBoxes.push_back({{cx, 0.0f, cz}, {sx, 3.0f, sz}, 0.0f});
}

inline void spawn(SceneDescription& scene, const char* type, float x, float z) {
    scene.spawns.push_back({type, {x, 0.0f, z}, 0.0f});
}

inline SceneDescription level_first_steps() {
    return charta_internal::buildLaunchScene(
        {}, {{"player", 0.0f, 0.0f}, {"coin", 3.0f, 0.0f}, {"exit", 6.0f, 0.0f}});
}

inline SceneDescription level_the_corridor() {
    return charta_internal::buildLaunchScene(
        {{0.0f, 2.0f, 10.0f, 0.4f}, {0.0f, -2.0f, 6.0f, 0.4f}, {4.0f, 0.0f, 0.4f, 4.0f}},
        {{"player", -3.0f, 0.0f}, {"coin", 0.0f, 0.0f}, {"coin", 3.0f, -1.0f}, {"exit", 3.0f, 1.0f}});
}

inline SceneDescription level_the_chase() {
    return charta_internal::buildLaunchScene({{0.0f, 4.0f, 12.0f, 0.4f}, {0.0f, -4.0f, 12.0f, 0.4f}},
                                             {{"player", -4.0f, 0.0f},
                                              {"enemy", 4.0f, 3.0f},
                                              {"coin", 0.0f, 0.0f},
                                              {"coin", 2.0f, -2.0f},
                                              {"exit", 5.0f, 0.0f}});
}

inline SceneDescription level_lock_and_key() {
    return charta_internal::buildLaunchScene({{0.0f, 3.0f, 12.0f, 0.4f}, {0.0f, -3.0f, 12.0f, 0.4f}},
                                             {{"player", -4.0f, 0.0f},
                                              {"key@1", -1.0f, 0.0f},
                                              {"coin", 1.0f, 1.0f},
                                              {"lock@1", 2.0f, -2.0f},
                                              {"exit", 5.0f, 0.0f}});
}

inline SceneDescription level_the_gauntlet() {
    return charta_internal::buildLaunchScene({{0.0f, 3.0f, 14.0f, 0.4f}, {0.0f, -3.0f, 14.0f, 0.4f}},
                                             {{"player", -5.0f, 0.0f},
                                              {"hazard", -1.0f, 1.0f},
                                              {"hazard", 1.0f, -1.0f},
                                              {"switch@2", 0.0f, 0.0f},
                                              {"toggle@2", 3.0f, 2.0f},
                                              {"coin", 2.0f, 0.0f},
                                              {"exit", 6.0f, 0.0f}});
}

inline SceneDescription level_the_push() {
    return charta_internal::buildLaunchScene(
        {{0.0f, 3.0f, 12.0f, 0.4f},
         {0.0f, -3.0f, 12.0f, 0.4f},
         {-6.0f, 0.0f, 0.4f, 6.0f},
         {6.0f, 0.0f, 0.4f, 6.0f}},
        {{"player", -4.0f, 0.0f}, {"block", -1.0f, 1.0f}, {"coin", 2.0f, 0.0f}, {"exit", 4.0f, -1.0f}});
}

inline SceneDescription level_crossroads() {
    return charta_internal::buildLaunchScene({{0.0f, 3.0f, 16.0f, 0.4f},
                                              {0.0f, -3.0f, 16.0f, 0.4f},
                                              {-8.0f, 0.0f, 0.4f, 6.0f},
                                              {8.0f, 0.0f, 0.4f, 6.0f}},
                                             {{"player", -6.0f, 0.0f},
                                              {"key@3", -4.0f, 1.0f},
                                              {"coin", -1.0f, -1.0f},
                                              {"enemy", 1.0f, 2.0f},
                                              {"lock@3", 3.0f, 2.0f},
                                              {"coin", 4.0f, -1.0f},
                                              {"exit", 6.0f, 0.0f}});
}

inline SceneDescription level_finale() {
    return charta_internal::buildLaunchScene({{0.0f, 4.0f, 20.0f, 0.4f},
                                              {0.0f, -4.0f, 20.0f, 0.4f},
                                              {-10.0f, 0.0f, 0.4f, 8.0f},
                                              {10.0f, 0.0f, 0.4f, 8.0f}},
                                             {{"player", -8.0f, 0.0f},
                                              {"coin", -4.0f, -1.0f},
                                              {"hazard", -2.0f, 2.0f},
                                              {"switch@4", 0.0f, -2.0f},
                                              {"toggle@4", 2.0f, 3.0f},
                                              {"block", 2.0f, 1.0f},
                                              {"coin", 4.0f, -1.0f},
                                              {"enemy", 5.0f, 2.0f},
                                              {"exit", 8.0f, 0.0f}});
}

} // namespace content

struct ContentLevel {
    std::string id;
    std::string world;
    int order = 0;
    SceneDescription (*build)() = nullptr;
};

inline std::vector<ContentLevel> launchManifest() {
    return {
        {"c1_first_steps", "campaign", 1, &content::level_first_steps},
        {"c2_corridor", "campaign", 2, &content::level_the_corridor},
        {"c3_chase", "campaign", 3, &content::level_the_chase},
        {"c4_lock_and_key", "campaign", 4, &content::level_lock_and_key},
        {"c5_gauntlet", "campaign", 5, &content::level_the_gauntlet},
        {"c6_the_push", "campaign", 6, &content::level_the_push},
        {"c7_crossroads", "campaign", 7, &content::level_crossroads},
        {"c8_finale", "campaign", 8, &content::level_finale},
    };
}

struct ContentCheck {
    std::string id;
    bool solvable = false;
    int par = -1;
};

inline std::vector<ContentCheck> validateContent(const std::vector<ContentLevel>& manifest) {
    std::vector<ContentCheck> results;
    results.reserve(manifest.size());
    for (const auto& entry : manifest) {
        const SolveResult solved = entry.build ? solve(loadGame(entry.build())) : SolveResult{};
        results.push_back({entry.id, solved.solvable, solved.par});
    }
    return results;
}

inline bool allContentFair(const std::vector<ContentLevel>& manifest) {
    for (const auto& check : validateContent(manifest)) {
        if (!check.solvable || check.par < 0) return false;
    }
    return true;
}

inline std::vector<std::string> weeklyRotation(const std::vector<ContentLevel>& manifest,
                                               std::uint64_t weekIndex, int count) {
    std::vector<std::string> selected;
    if (manifest.empty() || count <= 0) return selected;
    const auto n = static_cast<std::uint64_t>(manifest.size());
    std::uint64_t cursor = (weekIndex * 2654435761ULL) % n;
    const std::uint64_t step = 1 + (weekIndex * 40503ULL) % n;
    selected.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
        selected.push_back(manifest[static_cast<std::size_t>(cursor)].id);
        cursor = (cursor + step) % n;
    }
    return selected;
}

} // namespace IKore::game
