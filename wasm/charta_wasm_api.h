#pragma once

#include "core/detail/MiniJson.h"
#include "cv/Image.h"
#include "cv/Symbols.h"
#include "cv/Vectorize.h"
#include "game/DoodleRollback.h"
#include "game/DoodleScene.h"
#include "game/DungeonGame.h"
#include "game/GhostReplay.h"
#include "game/LevelFormat.h"
#include "game/LevelRepair.h"
#include "game/LevelReview.h"
#include "game/LevelShare.h"
#include "game/PhotoLevel.h"
#include "game/Solver.h"
#include "game/VerticalSlice.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace IKore::wasm {

namespace detail {

inline std::string boolJson(bool v) { return v ? "true" : "false"; }

inline std::string numJson(double v, int precision = 6) {
    if (!std::isfinite(v)) return "0";
    return IKore::charta_internal::compactNum(v, precision);
}

inline std::string strJson(const std::string& s) {
    return "\"" + IKore::charta_internal::escapeJson(s) + "\"";
}

inline std::string formatHex64(std::uint64_t value) {
    char buf[17];
    std::snprintf(buf, sizeof(buf), "%016llx", static_cast<unsigned long long>(value));
    return std::string(buf, 16);
}

inline std::string statusToString(game::GameStatus st) {
    switch (st) {
        case game::GameStatus::Playing: return "playing";
        case game::GameStatus::Won: return "won";
        case game::GameStatus::Lost: return "lost";
    }
    return "playing";
}

inline std::uint64_t computeGameDigest(const game::DungeonGame& game) noexcept {
    game::DoodleNetState net;
    net.games.push_back(game);
    return game::stateDigest(net);
}

inline bool isFiniteCoord(const ecs::Vec3& p) noexcept {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
           std::fabs(p.x) <= 10000.0f && std::fabs(p.z) <= 10000.0f;
}

inline bool isValidLevelSpec(const game::LevelSpec& spec) noexcept {
    if (!std::isfinite(spec.wallHeight) || !std::isfinite(spec.wallThickness)) return false;
    if (spec.wallHeight <= 0.0f || spec.wallHeight > 100.0f) return false;
    if (spec.wallThickness <= 0.0f || spec.wallThickness > 20.0f) return false;
    if (spec.walls.size() > 2048 || spec.symbols.size() > 2048) return false;
    std::size_t totalPts = 0;
    for (const auto& wall : spec.walls) {
        totalPts += wall.polyline.size();
        if (totalPts > 16384) return false;
        for (const auto& pt : wall.polyline) {
            if (!isFiniteCoord(pt)) return false;
        }
    }
    for (const auto& sym : spec.symbols) {
        if (!isFiniteCoord(sym.position) || !std::isfinite(sym.yaw)) return false;
    }
    return true;
}

inline world::City makeVerticalSliceCity() {
    world::City city;

    world::Region plaza;
    plaza.footprint = {
        {0.0f, 0.0f, 0.0f},
        {40.0f, 0.0f, 0.0f},
        {40.0f, 0.0f, 40.0f},
        {0.0f, 0.0f, 40.0f},
    };
    city.regions.push_back(std::move(plaza));

    world::Building block;
    block.center = {20.0f, 3.0f, 20.0f};
    block.size = {6.0f, 6.0f, 6.0f};
    block.footprint = {
        {17.0f, 0.0f, 17.0f},
        {23.0f, 0.0f, 17.0f},
        {23.0f, 0.0f, 23.0f},
        {17.0f, 0.0f, 23.0f},
    };
    city.buildings.push_back(std::move(block));
    return city;
}

inline std::vector<ecs::Vec3> snapshotSlicePositions(const game::VerticalSlice& slice) {
    std::vector<ecs::Vec3> out;
    out.reserve(slice.agentCount());
    for (std::size_t i = 0; i < slice.agentCount(); ++i) {
        out.push_back(slice.agentPosition(i));
    }
    return out;
}

inline bool exactPositionsMatch(const std::vector<ecs::Vec3>& a, const std::vector<ecs::Vec3>& b) noexcept {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].x != b[i].x || a[i].y != b[i].y || a[i].z != b[i].z) return false;
    }
    return true;
}

} // namespace detail

// Runs the deterministic VerticalSlice crowd-navigation, rewind, and replay pipeline.
inline std::string verticalSliceSummary() {
    game::VerticalSlice::Config cfg;
    cfg.cellSize = 1.0f;
    cfg.agentRadius = 0.3f;
    cfg.boundsMargin = 4.0f;
    cfg.agentSpeed = 8.0f;
    cfg.fixedDelta = 1.0 / 60.0;
    cfg.historyCapacity = 1024;
    cfg.seed = 1;

    game::VerticalSlice slice(cfg);
    if (!slice.buildFrom(detail::makeVerticalSliceCity())) {
        return "{\"ok\":false,\"agents\":0,\"ticks\":0,\"rewindTick\":0,"
               "\"arrived\":0,\"rewoundArrived\":0,\"replayedArrived\":0,\"matches\":false}";
    }

    slice.setGoal(ecs::Vec3{36.0f, 0.0f, 36.0f});
    const std::size_t agents = slice.spawnCrowd(16);

    int moving = slice.agentsMoving();
    for (int i = 0; i < 900 && (i == 0 || moving > 0); ++i) {
        moving = slice.step();
    }

    const std::uint64_t endTick = slice.tick();
    const std::size_t arrived = slice.arrivedCount();
    const std::vector<ecs::Vec3> endPositions = detail::snapshotSlicePositions(slice);

    const std::uint64_t targetRewind = std::max(slice.oldestTick(), endTick / 2);
    const bool rewound = slice.rewindTo(targetRewind);
    const std::size_t rewoundArrived = slice.arrivedCount();

    while (slice.tick() < endTick) {
        slice.step();
    }
    const std::size_t replayedArrived = slice.arrivedCount();
    const std::vector<ecs::Vec3> replayedPositions = detail::snapshotSlicePositions(slice);
    const bool matches = rewound && (replayedArrived == arrived) &&
                         detail::exactPositionsMatch(endPositions, replayedPositions);

    return "{\"ok\":true,\"agents\":" + std::to_string(agents) +
           ",\"ticks\":" + std::to_string(endTick) +
           ",\"rewindTick\":" + std::to_string(targetRewind) +
           ",\"arrived\":" + std::to_string(arrived) +
           ",\"rewoundArrived\":" + std::to_string(rewoundArrived) +
           ",\"replayedArrived\":" + std::to_string(replayedArrived) +
           ",\"matches\":" + detail::boolJson(matches) + "}";
}

// Parses a LevelSpec JSON string, converts via DoodleScene::convert, and runs Solver::validateLevel.
inline std::string solveLevelJson(const std::string& levelJson) {
    game::LevelSpec spec;
    if (!game::fromLevelJson(levelJson, spec) || !detail::isValidLevelSpec(spec)) {
        return "{\"ok\":false,\"solvable\":false,\"par\":-1,\"totalCoins\":0,"
               "\"reachableCoins\":0,\"exitReachable\":false,\"unreachableObjectives\":0,"
               "\"error\":\"invalid level json\"}";
    }

    const game::SceneDescription scene = game::convert(spec);
    const game::SolveResult res = game::validateLevel(scene);

    return "{\"ok\":true,\"solvable\":" + detail::boolJson(res.solvable) +
           ",\"par\":" + std::to_string(res.par) +
           ",\"totalCoins\":" + std::to_string(res.totalCoins) +
           ",\"reachableCoins\":" + std::to_string(res.reachableCoins) +
           ",\"exitReachable\":" + detail::boolJson(res.exitReachable) +
           ",\"unreachableObjectives\":" + std::to_string(res.unreachableObjectives) + "}";
}

// Repairs unreachable coins/exit via LevelRepair and serializes the repaired LevelSpec JSON.
inline std::string repairLevelJson(const std::string& levelJson) {
    game::LevelSpec spec;
    if (!game::fromLevelJson(levelJson, spec) || !detail::isValidLevelSpec(spec)) {
        return "{\"ok\":false,\"repaired\":false,\"wasSolvable\":false,\"nowSolvable\":false,"
               "\"edits\":0,\"par\":-1,\"levelJson\":\"\",\"error\":\"invalid level json\"}";
    }

    const game::DungeonGame base = game::loadGame(game::convert(spec));
    const game::RepairResult rep = game::repairLevel(base);

    if (!rep.edits.empty()) {
        std::size_t coinIdx = 0;
        for (auto& sym : spec.symbols) {
            int linkId = 0;
            const std::string kind = game::detail::splitSpawnTag(sym.type, linkId);
            if ((kind == "coin" || kind == "treasure") && coinIdx < rep.level.coins.size()) {
                sym.position = rep.level.coins[coinIdx++].position;
            } else if ((kind == "exit" || kind == "door") && rep.level.hasExit) {
                sym.position = rep.level.exitPosition;
            }
        }
    }

    const std::string outJson = game::toLevelJson(spec);
    const game::SolveResult solved = game::validateLevel(game::convert(spec));
    const bool repaired = !rep.edits.empty() && solved.solvable;

    return "{\"ok\":true,\"repaired\":" + detail::boolJson(repaired) +
           ",\"wasSolvable\":" + detail::boolJson(rep.wasSolvable) +
           ",\"nowSolvable\":" + detail::boolJson(solved.solvable) +
           ",\"edits\":" + std::to_string(rep.edits.size()) +
           ",\"par\":" + std::to_string(solved.par) +
           ",\"levelJson\":" + detail::strJson(outJson) + "}";
}

// Encodes level JSON into a content-addressed DDL1 share code.
inline std::string encodeShareCode(const std::string& levelJson) {
    return game::encodeShare(levelJson);
}

// Decodes and checksum-verifies a DDL1 share code, returning JSON {ok, code, levelJson}.
inline std::string decodeShareCode(const std::string& share) {
    const game::ShareImport imp = game::decodeShare(share);
    return "{\"ok\":" + detail::boolJson(imp.ok) +
           ",\"code\":" + detail::strJson(imp.code) +
           ",\"levelJson\":" + detail::strJson(imp.levelJson) + "}";
}

// Decodes a DDG1 ghost share code against levelJson and replays it deterministically.
inline std::string verifyGhostReplay(const std::string& levelJson, const std::string& ghostShare) {
    game::LevelSpec spec;
    if (!game::fromLevelJson(levelJson, spec) || !detail::isValidLevelSpec(spec)) {
        return "{\"ok\":false,\"valid\":false,\"won\":false,\"steps\":0,\"clearTime\":0,"
               "\"status\":\"invalid\",\"coinsCollected\":0,\"totalCoins\":0,"
               "\"levelCode\":\"\",\"traceCode\":\"\",\"stateDigest\":\"\","
               "\"error\":\"invalid level json\"}";
    }

    const game::GhostImport imp = game::decodeGhost(ghostShare, levelJson);
    if (!imp.ok || !std::isfinite(imp.trace.dt) || imp.trace.dt <= 0.0) {
        return "{\"ok\":false,\"valid\":false,\"won\":false,\"steps\":0,\"clearTime\":0,"
               "\"status\":\"invalid\",\"coinsCollected\":0,\"totalCoins\":0,"
               "\"levelCode\":" + detail::strJson(game::peekGhostLevelCode(ghostShare)) +
               ",\"traceCode\":\"\",\"stateDigest\":\"\","
               "\"error\":\"invalid or mismatched ghost share\"}";
    }

    game::GhostPlayback playback(levelJson, imp.trace);
    if (!playback.valid()) {
        return "{\"ok\":false,\"valid\":false,\"won\":false,\"steps\":0,\"clearTime\":0,"
               "\"status\":\"invalid\",\"coinsCollected\":0,\"totalCoins\":0,"
               "\"levelCode\":" + detail::strJson(imp.levelCode) +
               ",\"traceCode\":" + detail::strJson(imp.traceCode) +
               ",\"stateDigest\":\"\",\"error\":\"playback initialization failed\"}";
    }

    while (playback.step()) {
    }

    const game::DungeonGame& finalGame = playback.game();
    const int steps = static_cast<int>(playback.tick());
    const double clearTime = static_cast<double>(steps) * imp.trace.dt;
    const std::string digest = detail::formatHex64(detail::computeGameDigest(finalGame));

    return "{\"ok\":true,\"valid\":true,\"won\":" + detail::boolJson(finalGame.won()) +
           ",\"steps\":" + std::to_string(steps) +
           ",\"clearTime\":" + detail::numJson(clearTime, 9) +
           ",\"status\":" + detail::strJson(detail::statusToString(finalGame.status)) +
           ",\"coinsCollected\":" + std::to_string(finalGame.coinsCollected) +
           ",\"totalCoins\":" + std::to_string(finalGame.totalCoins) +
           ",\"levelCode\":" + detail::strJson(imp.levelCode) +
           ",\"traceCode\":" + detail::strJson(imp.traceCode) +
           ",\"stateDigest\":" + detail::strJson(digest) + "}";
}

// Runs the PhotoLevel rectification, symbol detection, wall vectorization, and solver pipeline on raw RGBA bytes.
inline std::string photoRgbaToLevel(const std::uint8_t* rgba, std::size_t byteLen, int width, int height) {
    if (!rgba || width < 8 || height < 8 || width > 2048 || height > 2048) {
        return "{\"ok\":false,\"levelJson\":\"\",\"solvable\":false,\"par\":-1,"
               "\"walls\":0,\"symbols\":0,\"totalCoins\":0,\"reachableCoins\":0,\"exitReachable\":false,"
               "\"error\":\"invalid image dimensions\"}";
    }
    const std::size_t expectedBytes =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u;
    if (byteLen != expectedBytes) {
        return "{\"ok\":false,\"levelJson\":\"\",\"solvable\":false,\"par\":-1,"
               "\"walls\":0,\"symbols\":0,\"totalCoins\":0,\"reachableCoins\":0,\"exitReachable\":false,"
               "\"error\":\"rgba buffer length mismatch\"}";
    }

    cv::Image rgb(width, height, 3);
    const std::size_t pixelCount = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    for (std::size_t i = 0; i < pixelCount; ++i) {
        rgb.data[i * 3 + 0] = rgba[i * 4 + 0];
        rgb.data[i * 3 + 1] = rgba[i * 4 + 1];
        rgb.data[i * 3 + 2] = rgba[i * 4 + 2];
    }

    game::PhotoLevelOptions photoOpt;
    photoOpt.rectifiedSize = 160;
    const cv::Image rectified = game::rectifyPhoto(rgb, photoOpt.rectifiedSize);
    const std::vector<cv::SymbolInstance> symbols = cv::detectSymbols(rectified, photoOpt.spawn.detect);

    // Clear detected chromatic symbol footprints to paper-white before wall vectorization
    // so colored markers (e.g. blue exits, red enemies) are not mistaken for dark wall ink.
    cv::Image wallOnly = rectified;
    for (const auto& sym : symbols) {
        const int y0 = std::max(0, sym.minY - 2);
        const int y1 = std::min(wallOnly.height - 1, sym.maxY + 2);
        const int x0 = std::max(0, sym.minX - 2);
        const int x1 = std::min(wallOnly.width - 1, sym.maxX + 2);
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                wallOnly.set(x, y, 0, 255);
                wallOnly.set(x, y, 1, 255);
                wallOnly.set(x, y, 2, 255);
            }
        }
    }

    const std::vector<cv::Polyline> walls = cv::vectorizeWalls(wallOnly);
    constexpr float kWorldScale = 0.05f;
    const game::InterpretedLevel interpreted =
        game::assembleLevel(walls, symbols, kWorldScale, 3.0f, 0.2f);
    const game::LevelSpec spec = interpreted.toLevelSpec();
    const std::string levelJson = game::toLevelJson(spec);
    const game::SolveResult solved = game::validateLevel(game::convert(spec));

    return "{\"ok\":true,\"levelJson\":" + detail::strJson(levelJson) +
           ",\"solvable\":" + detail::boolJson(solved.solvable) +
           ",\"par\":" + std::to_string(solved.par) +
           ",\"walls\":" + std::to_string(spec.walls.size()) +
           ",\"symbols\":" + std::to_string(spec.symbols.size()) +
           ",\"totalCoins\":" + std::to_string(solved.totalCoins) +
           ",\"reachableCoins\":" + std::to_string(solved.reachableCoins) +
           ",\"exitReachable\":" + detail::boolJson(solved.exitReachable) + "}";
}

inline std::string photoRgbaToLevel(const std::vector<std::uint8_t>& rgbaBytes, int width, int height) {
    return photoRgbaToLevel(rgbaBytes.data(), rgbaBytes.size(), width, height);
}

// Stateful deterministic DungeonGame session suitable for both WASM Embind and native parity checks.
class WasmDungeonSession {
public:
    WasmDungeonSession() = default;

    bool loadFromLevelJson(const std::string& levelJson) {
        game::LevelSpec spec;
        if (!game::fromLevelJson(levelJson, spec) || !detail::isValidLevelSpec(spec)) {
            return false;
        }
        game_ = game::loadGame(game::convert(spec));
        tick_ = 0;
        loaded_ = true;
        return true;
    }

    bool step(float moveX, float moveZ, float dt) {
        if (!loaded_ || game_.status != game::GameStatus::Playing) return false;
        if (!std::isfinite(moveX) || !std::isfinite(moveZ) || !std::isfinite(dt) || dt <= 0.0f) {
            return false;
        }
        game_.update(game::GameInput{moveX, moveZ}, dt);
        ++tick_;
        return true;
    }

    std::string status() const {
        if (!loaded_) return "unloaded";
        return detail::statusToString(game_.status);
    }

    std::uint64_t stateDigestU64() const noexcept {
        return detail::computeGameDigest(game_);
    }

    std::string stateDigest() const {
        return detail::formatHex64(stateDigestU64());
    }

    std::uint64_t tick() const noexcept { return tick_; }
    bool isLoaded() const noexcept { return loaded_; }
    const game::DungeonGame& game() const noexcept { return game_; }

    std::string stateJson() const {
        std::string out = "{\"loaded\":" + detail::boolJson(loaded_) +
                          ",\"status\":" + detail::strJson(status()) +
                          ",\"tick\":" + std::to_string(tick_) +
                          ",\"player\":{\"x\":" + detail::numJson(game_.playerPosition.x) +
                          ",\"y\":" + detail::numJson(game_.playerPosition.y) +
                          ",\"z\":" + detail::numJson(game_.playerPosition.z) + "}" +
                          ",\"coinsCollected\":" + std::to_string(game_.coinsCollected) +
                          ",\"totalCoins\":" + std::to_string(game_.totalCoins) +
                          ",\"coinsRemaining\":" + std::to_string(game_.coinsRemaining()) +
                          ",\"hasExit\":" + detail::boolJson(game_.hasExit) +
                          ",\"exit\":{\"x\":" + detail::numJson(game_.exitPosition.x) +
                          ",\"y\":" + detail::numJson(game_.exitPosition.y) +
                          ",\"z\":" + detail::numJson(game_.exitPosition.z) + "}" +
                          ",\"enemies\":[";
        for (std::size_t i = 0; i < game_.enemies.size(); ++i) {
            if (i > 0) out.push_back(',');
            out += "{\"x\":" + detail::numJson(game_.enemies[i].position.x) +
                   ",\"z\":" + detail::numJson(game_.enemies[i].position.z) + "}";
        }
        out += "],\"stateDigest\":" + detail::strJson(stateDigest()) + "}";
        return out;
    }

private:
    game::DungeonGame game_{};
    std::uint64_t tick_ = 0;
    bool loaded_ = false;
};

} // namespace IKore::wasm
