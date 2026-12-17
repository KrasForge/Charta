#pragma once

#include "game/Campaign.h"
#include "game/DoodleScene.h"
#include "game/LevelFormat.h"

#include <cstddef>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace IKore::game {

struct TutorialLevel {
    std::string name;
    LevelSpec spec;
    std::vector<std::string> hints;
};

namespace detail {

struct TutorialPlacement {
    const char* kind;
    float x;
    float z;
};

inline TutorialLevel buildTutorialStage(const char* title, float x0, float z0, float x1, float z1,
                                        std::initializer_list<TutorialPlacement> items,
                                        std::initializer_list<const char*> prompts) {
    TutorialLevel stage;
    stage.name = title;
    Wall boundary;
    boundary.polyline = {
        {x0, 0.0f, z0}, {x1, 0.0f, z0}, {x1, 0.0f, z1}, {x0, 0.0f, z1}, {x0, 0.0f, z0},
    };
    stage.spec.walls.push_back(std::move(boundary));
    stage.spec.symbols.reserve(items.size());
    for (const auto& item : items) stage.spec.symbols.push_back({item.kind, {item.x, 0.0f, item.z}, 0.0f});
    stage.hints.reserve(prompts.size());
    for (const char* line : prompts) stage.hints.emplace_back(line);
    return stage;
}

} // namespace detail

inline std::vector<TutorialLevel> tutorialLevels() {
    using detail::buildTutorialStage;
    return {
        buildTutorialStage("First Steps", 0.0f, 0.0f, 12.0f, 8.0f,
                           {{"player", 2.0f, 2.0f}, {"exit", 10.0f, 6.0f}},
                           {"Use the controls to move.", "Reach the glowing exit to finish."}),
        buildTutorialStage("Shiny Things", 0.0f, 0.0f, 12.0f, 8.0f,
                           {{"player", 2.0f, 2.0f},
                            {"coin", 6.0f, 4.0f},
                            {"coin", 9.0f, 2.0f},
                            {"exit", 10.0f, 6.0f}},
                           {"Collect every coin.", "The exit opens once all coins are gathered."}),
        buildTutorialStage("Locked In", 0.0f, -0.9f, 18.0f, 0.9f,
                           {{"player", 1.5f, 0.0f},
                            {"key@1", 5.0f, 0.0f},
                            {"lock@1", 10.0f, 0.0f},
                            {"exit", 16.0f, 0.0f}},
                           {"Grab the key.", "The matching locked door opens once you hold its key."}),
        buildTutorialStage("Flip the Switch", 0.0f, -0.9f, 18.0f, 0.9f,
                           {{"player", 1.5f, 0.0f},
                            {"switch@1", 5.0f, 0.0f},
                            {"toggle@1", 10.0f, 0.0f},
                            {"exit", 16.0f, 0.0f}},
                           {"Step on the switch.", "It opens the wall blocking your way."}),
        buildTutorialStage("Watch Your Step", 0.0f, -4.0f, 16.0f, 4.0f,
                           {{"player", 2.0f, 0.0f}, {"hazard", 8.0f, 0.0f}, {"exit", 14.0f, 0.0f}},
                           {"Spikes hurt - do not touch them.", "Go around to reach the exit."}),
    };
}

inline CampaignWorld tutorialWorld() {
    const auto stages = tutorialLevels();
    CampaignWorld world;
    world.name = "Tutorial";
    world.requiredToAdvance = static_cast<int>(stages.size());
    world.levels.reserve(stages.size());
    for (std::size_t idx = 0; idx < stages.size(); ++idx) {
        world.levels.push_back({"tut" + std::to_string(idx), stages[idx].name, toLevelJson(stages[idx].spec)});
    }
    return world;
}

} // namespace IKore::game
