#pragma once

#include "cv/Rectify.h"
#include "game/SymbolSpawns.h"

#include <utility>
#include <vector>

namespace IKore::game {

struct PhotoLevelOptions {
    int rectifiedSize = 256;
    SymbolSpawnOptions spawn{};
};

inline cv::Image rectifyPhoto(const cv::Image& photo, int rectifiedSize = 256) {
    return cv::rectify(photo, rectifiedSize);
}

inline std::vector<EntitySpawn> detectSpawnsFromPhoto(const cv::Image& photo,
                                                      const PhotoLevelOptions& opt = {}) {
    return detectSpawns(cv::rectify(photo, opt.rectifiedSize), opt.spawn);
}

inline DungeonGame loadPhotoGame(const cv::Image& photo, const PhotoLevelOptions& opt = {},
                                 std::vector<world::Box> wallBoxes = {}) {
    SceneDescription desc;
    desc.wallBoxes = std::move(wallBoxes);
    desc.spawns = detectSpawnsFromPhoto(photo, opt);
    return loadGame(desc);
}

} // namespace IKore::game
