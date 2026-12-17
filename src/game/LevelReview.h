#pragma once

#include "cv/Symbols.h"
#include "cv/Vectorize.h"
#include "game/DoodleScene.h"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace IKore::game {

struct ReviewSymbol {
    std::string type;
    ecs::Vec3 position{};
    float confidence = 1.0f;
    bool needsReview = false;
    bool reviewed = false;
};

enum class IssueKind { LowConfidenceSymbol, NoPlayerStart, NoExit, NoWalls };

struct LevelIssue {
    IssueKind kind;
    int symbolIndex;
    std::string message;
};

class InterpretedLevel {
public:
    std::vector<Wall> walls;
    std::vector<ReviewSymbol> symbols;
    float wallHeight = 3.0f;
    float wallThickness = 0.2f;

    void setSymbolType(std::size_t idx, const std::string& type) {
        if (idx >= symbols.size()) return;
        symbols[idx].type = type;
        symbols[idx].reviewed = true;
        symbols[idx].needsReview = false;
    }

    void markReviewed(std::size_t idx) {
        if (idx < symbols.size()) symbols[idx].reviewed = true;
    }

    void moveSymbol(std::size_t idx, const ecs::Vec3& pos) {
        if (idx < symbols.size()) symbols[idx].position = pos;
    }

    void deleteSymbol(std::size_t idx) {
        if (idx < symbols.size()) symbols.erase(symbols.begin() + static_cast<std::ptrdiff_t>(idx));
    }

    void addSymbol(const std::string& type, const ecs::Vec3& pos) {
        symbols.push_back({type, pos, 1.0f, false, true});
    }

    void addWall(const Wall& w) { walls.push_back(w); }

    void deleteWall(std::size_t idx) {
        if (idx < walls.size()) walls.erase(walls.begin() + static_cast<std::ptrdiff_t>(idx));
    }

    bool hasSymbolType(const std::string& type) const {
        for (const auto& s : symbols) {
            if (s.type == type) return true;
        }
        return false;
    }

    std::vector<LevelIssue> issues() const {
        std::vector<LevelIssue> found;
        for (std::size_t i = 0; i < symbols.size(); ++i) {
            if (symbols[i].needsReview && !symbols[i].reviewed) {
                found.push_back({IssueKind::LowConfidenceSymbol, static_cast<int>(i),
                                 "low-confidence symbol '" + symbols[i].type + "' needs review"});
            }
        }
        if (walls.empty()) found.push_back({IssueKind::NoWalls, -1, "no walls detected"});
        if (!hasSymbolType("player")) found.push_back({IssueKind::NoPlayerStart, -1, "no player start placed"});
        if (!hasSymbolType("exit") && !hasSymbolType("door")) {
            found.push_back({IssueKind::NoExit, -1, "no exit placed"});
        }
        return found;
    }

    bool readyToPlay() const { return issues().empty(); }

    int pendingReviewCount() const noexcept {
        int pending = 0;
        for (const auto& s : symbols) pending += (s.needsReview && !s.reviewed) ? 1 : 0;
        return pending;
    }

    LevelSpec toLevelSpec() const {
        LevelSpec spec;
        spec.wallHeight = wallHeight;
        spec.wallThickness = wallThickness;
        spec.walls = walls;
        spec.symbols.reserve(symbols.size());
        for (const auto& s : symbols) spec.symbols.push_back({s.type, s.position, 0.0f});
        return spec;
    }
};

inline InterpretedLevel assembleLevel(const std::vector<cv::Polyline>& wallPolylines,
                                      const std::vector<cv::SymbolInstance>& symbols,
                                      float worldScale = 1.0f, float wallHeight = 3.0f,
                                      float wallThickness = 0.2f) {
    InterpretedLevel lvl;
    lvl.wallHeight = wallHeight;
    lvl.wallThickness = wallThickness;
    lvl.walls.reserve(wallPolylines.size());
    for (const auto& poly : wallPolylines) {
        Wall w;
        w.polyline.reserve(poly.size());
        for (const auto& pt : poly) w.polyline.push_back({pt.x * worldScale, 0.0f, pt.y * worldScale});
        lvl.walls.push_back(std::move(w));
    }
    lvl.symbols.reserve(symbols.size());
    for (const auto& sym : symbols) {
        lvl.symbols.push_back({sym.result.object, {sym.cx * worldScale, 0.0f, sym.cy * worldScale},
                               sym.result.confidence, sym.result.lowConfidence, false});
    }
    return lvl;
}

} // namespace IKore::game
