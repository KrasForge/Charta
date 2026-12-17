#pragma once

#include "cv/Image.h"
#include "cv/Rectify.h"
#include "cv/Symbols.h"
#include "cv/Topology.h"
#include "cv/Vectorize.h"
#include "game/DoodleScene.h"
#include "game/DungeonGame.h"
#include "game/LevelFormat.h"
#include "game/LevelReview.h"
#include "game/TourCamera.h"

#include <string>
#include <vector>

namespace IKore::doodle {

using Vec3 = ecs::Vec3;
using Image = cv::Image;
using Polyline = cv::Polyline;
using SymbolInstance = cv::SymbolInstance;
using Topology = cv::Topology;

using Wall = game::Wall;
using Symbol = game::Symbol;
using LevelSpec = game::LevelSpec;
using SceneDescription = game::SceneDescription;
using Mesh = game::Mesh;
using EntitySpawn = game::EntitySpawn;
using InterpretedLevel = game::InterpretedLevel;
using LevelIssue = game::LevelIssue;
using DungeonGame = game::DungeonGame;
using TourController = game::TourController;

using game::convert;
using game::loadGame;

struct Options {
    bool rectifyFirst = true;
    int rectifiedSize = 256;
    cv::VectorizeOptions vectorize{};
    cv::SymbolOptions symbols{};
    float worldScale = 1.0f; // world units per pixel
    float wallHeight = 3.0f;
    float wallThickness = 0.2f;
};

inline InterpretedLevel interpretPhoto(const Image& photo, const Options& opt = {}) {
    Image rectified;
    const Image* img = &photo;
    if (opt.rectifyFirst) {
        rectified = cv::rectify(photo, opt.rectifiedSize);
        img = &rectified;
    }
    const auto walls = cv::vectorizeWalls(*img, opt.vectorize);
    const auto syms = cv::detectSymbols(*img, opt.symbols);
    return game::assembleLevel(walls, syms, opt.worldScale, opt.wallHeight, opt.wallThickness);
}

inline SceneDescription buildScene(const LevelSpec& spec) {
    return game::convert(spec);
}

inline SceneDescription buildScene(const InterpretedLevel& level) {
    return game::convert(level.toLevelSpec());
}

inline Topology analyzeTopology(const std::vector<Polyline>& walls, float gridSize = 10.0f) {
    return cv::buildTopology(walls, gridSize);
}

inline std::string saveLevel(const LevelSpec& spec) {
    return game::toLevelJson(spec);
}

inline bool loadLevel(const std::string& text, LevelSpec& out) {
    return game::fromLevelJson(text, out);
}

} // namespace IKore::doodle
