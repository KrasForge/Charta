#pragma once

#include "cv/Symbols.h"
#include "game/DungeonGame.h"

#include <string>
#include <utility>
#include <vector>

namespace IKore::game {

struct SymbolSpawnOptions {
    float worldScale = 1.0f;
    cv::SymbolOptions detect{};
    bool dropUnknown = false;
    bool extendedVocabulary = false;
};

inline std::vector<EntitySpawn> placeSpawns(const std::vector<cv::SymbolInstance>& symbols,
                                            const SymbolSpawnOptions& opt = {}) {
    std::vector<EntitySpawn> out;
    out.reserve(symbols.size());
    for (const auto& sym : symbols) {
        if (opt.dropUnknown && sym.result.color == cv::ColorClass::Unknown) continue;
        std::string kind = opt.extendedVocabulary
                               ? std::string(cv::extendedObject(sym.result.color, sym.result.shape))
                               : sym.result.object;
        if (kind.empty()) continue;
        out.push_back({std::move(kind), {sym.cx * opt.worldScale, 0.0f, sym.cy * opt.worldScale}, 0.0f});
    }
    return out;
}

inline std::vector<EntitySpawn> detectSpawns(const cv::Image& img, const SymbolSpawnOptions& opt = {}) {
    return placeSpawns(cv::detectSymbols(img, opt.detect), opt);
}

inline SceneDescription symbolsToScene(const cv::Image& img, const SymbolSpawnOptions& opt = {},
                                       std::vector<world::Box> wallBoxes = {}) {
    SceneDescription desc;
    desc.wallBoxes = std::move(wallBoxes);
    desc.spawns = detectSpawns(img, opt);
    return desc;
}

inline DungeonGame loadSymbolGame(const cv::Image& img, const SymbolSpawnOptions& opt = {},
                                  std::vector<world::Box> wallBoxes = {}) {
    return loadGame(symbolsToScene(img, opt, std::move(wallBoxes)));
}

} // namespace IKore::game
