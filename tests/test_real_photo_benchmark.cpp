// Real-photo capture & glyph recognition benchmark - issue #473.
//
// Evaluates Charta's CV-to-Solver pipeline (applyPhotoStress -> PhotoLevel ->
// vectorizeWallsRobust -> DungeonGame -> Solver -> LevelRepair) and glyph-ML
// recognizers (digit classifier & 7-class SymbolRecognizer) across deterministic
// photometric and geometric phone-capture stress profiles.
//
// Prints a crisp per-profile & per-stage attribution table, verifies byte-level
// and outcome-level determinism, and enforces realistic regression gates.
//
// Pure std + header-only:
//   g++ -std=c++17 -O2 -I src tests/test_real_photo_benchmark.cpp -o test_real_photo_benchmark

#include "cv/Image.h"
#include "cv/PhotoStress.h"
#include "cv/Rectify.h"
#include "cv/Robust.h"
#include "cv/Symbols.h"
#include "cv/Vectorize.h"
#include "game/DoodleScene.h"
#include "game/GlyphDigits.h"
#include "game/LevelRepair.h"
#include "game/PhotoLevel.h"
#include "game/Solver.h"
#include "ml/SymbolRecognizer.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

using namespace IKore;

static int g_failures = 0;

#define CHECK(cond)                                               \
    do {                                                          \
        if (!(cond)) {                                            \
            std::printf("FAIL (line %d): %s\n", __LINE__, #cond); \
            ++g_failures;                                         \
        }                                                         \
    } while (0)

namespace {

constexpr int kSheetSize = 96;
constexpr int kRectifiedSize = 96;
constexpr float kWorldScale = 0.125f; // 96 px -> 12.0 x 12.0 world units
constexpr int kGlyphSheetSize = 112;

// ---------------------------------------------------------------------------
// Synthetic Doodlebound sheet drawing primitives
// ---------------------------------------------------------------------------

void setRgb(cv::Image& img, int x, int y, int r, int g, int b) noexcept {
    if (!img.inBounds(x, y)) return;
    img.set(x, y, 0, static_cast<std::uint8_t>(std::clamp(r, 0, 255)));
    img.set(x, y, 1, static_cast<std::uint8_t>(std::clamp(g, 0, 255)));
    img.set(x, y, 2, static_cast<std::uint8_t>(std::clamp(b, 0, 255)));
}

void fillPaper(cv::Image& img, int r = 250, int g = 250, int b = 248) {
    for (int y = 0; y < img.height; ++y) {
        for (int x = 0; x < img.width; ++x) setRgb(img, x, y, r, g, b);
    }
}

void drawDisk(cv::Image& img, int cx, int cy, int radius, int r, int g, int b) {
    const int r2 = radius * radius;
    for (int dy = -radius; dy <= radius; ++dy) {
        for (int dx = -radius; dx <= radius; ++dx) {
            if (dx * dx + dy * dy <= r2) setRgb(img, cx + dx, cy + dy, r, g, b);
        }
    }
}

void drawWallSegment(cv::Image& img, int x0, int y0, int x1, int y1, int halfThick = 1) {
    const int loX = std::min(x0, x1);
    const int hiX = std::max(x0, x1);
    const int loY = std::min(y0, y1);
    const int hiY = std::max(y0, y1);
    for (int y = loY; y <= hiY; ++y) {
        for (int x = loX; x <= hiX; ++x) {
            for (int dy = -halfThick; dy <= halfThick; ++dy) {
                for (int dx = -halfThick; dx <= halfThick; ++dx) {
                    setRgb(img, x + dx, y + dy, 24, 24, 24);
                }
            }
        }
    }
}

void stampMaskInk(cv::Image& img, const cv::Mask& mask, int ox, int oy, int inkVal = 24) {
    for (int y = 0; y < mask.height; ++y) {
        for (int x = 0; x < mask.width; ++x) {
            if (mask.get(x, y)) setRgb(img, ox + x, oy + y, inkVal, inkVal, inkVal);
        }
    }
}

struct CropBox {
    int label = 0;
    int x0 = 0;
    int y0 = 0;
    int w = 0;
    int h = 0;
};

struct BenchmarkSheet {
    std::string name;
    cv::Image clean;
    CropBox embeddedDigit{};
};

BenchmarkSheet makeSingleRoomSheet() {
    BenchmarkSheet s;
    s.name = "single_room";
    s.clean = cv::Image(kSheetSize, kSheetSize, 3);
    fillPaper(s.clean);

    // Closed outer walls
    drawWallSegment(s.clean, 8, 8, 87, 8);
    drawWallSegment(s.clean, 8, 87, 87, 87);
    drawWallSegment(s.clean, 8, 8, 8, 87);
    drawWallSegment(s.clean, 87, 8, 87, 87);

    // Green start, yellow coin, red enemy, blue exit
    drawDisk(s.clean, 26, 48, 5, 30, 178, 55);  // player
    drawDisk(s.clean, 48, 28, 5, 232, 196, 12); // coin
    drawDisk(s.clean, 48, 68, 5, 226, 42, 42);  // enemy
    drawDisk(s.clean, 70, 48, 5, 36, 98, 226);  // exit

    // Embedded glyph digit '3' in top-right corner
    const cv::Mask dig = game::renderDigit(3, 2, 0);
    const int dx = 71;
    const int dy = 13;
    stampMaskInk(s.clean, dig, dx, dy);
    s.embeddedDigit = {3, dx - 3, dy - 3, dig.width + 6, dig.height + 6};
    return s;
}

BenchmarkSheet makeMultiRoomSheet() {
    BenchmarkSheet s;
    s.name = "three_room";
    s.clean = cv::Image(kSheetSize, kSheetSize, 3);
    fillPaper(s.clean);

    // Three-room floor plan with two wide doorways (matching the Android demo sheet)
    drawWallSegment(s.clean, 6, 6, 89, 6);
    drawWallSegment(s.clean, 6, 89, 89, 89);
    drawWallSegment(s.clean, 6, 6, 6, 89);
    drawWallSegment(s.clean, 89, 6, 89, 89);

    drawWallSegment(s.clean, 34, 6, 34, 34);
    drawWallSegment(s.clean, 34, 62, 34, 89);
    drawWallSegment(s.clean, 62, 6, 62, 34);
    drawWallSegment(s.clean, 62, 62, 62, 89);

    drawDisk(s.clean, 20, 48, 5, 30, 178, 55);  // green start (room 1)
    drawDisk(s.clean, 48, 26, 5, 232, 196, 12); // yellow coin (room 2)
    drawDisk(s.clean, 48, 70, 5, 226, 42, 42);  // red enemy (room 2)
    drawDisk(s.clean, 76, 48, 5, 36, 98, 226);  // blue exit (room 3)

    // Embedded glyph digit '7' in room 3 top corner
    const cv::Mask dig = game::renderDigit(7, 2, 0);
    const int dx = 72;
    const int dy = 12;
    stampMaskInk(s.clean, dig, dx, dy);
    s.embeddedDigit = {7, dx - 3, dy - 3, dig.width + 6, dig.height + 6};
    return s;
}

// Sealed-room sheet (divider has no doorway) used to verify LevelRepair recovery on stressed photos.
BenchmarkSheet makeSealedRoomSheet() {
    BenchmarkSheet s;
    s.name = "sealed_repair";
    s.clean = cv::Image(kSheetSize, kSheetSize, 3);
    fillPaper(s.clean);

    drawWallSegment(s.clean, 8, 8, 87, 8);
    drawWallSegment(s.clean, 8, 87, 87, 87);
    drawWallSegment(s.clean, 8, 8, 8, 87);
    drawWallSegment(s.clean, 87, 8, 87, 87);
    drawWallSegment(s.clean, 48, 8, 48, 87); // sealed divider

    drawDisk(s.clean, 26, 48, 5, 30, 178, 55);  // player (left room)
    drawDisk(s.clean, 26, 26, 5, 232, 196, 12); // coin (left room)
    drawDisk(s.clean, 70, 48, 5, 36, 98, 226);  // exit (sealed right room)
    return s;
}

// ---------------------------------------------------------------------------
// Combined glyph calibration sheet (digits 0..9 in top half, 7 symbols in bottom half)
// ---------------------------------------------------------------------------

struct CombinedGlyphSheet {
    cv::Image clean;
    std::vector<CropBox> digits;
    std::vector<CropBox> symbols;
};

CombinedGlyphSheet makeCombinedGlyphSheet() {
    CombinedGlyphSheet gs;
    gs.clean = cv::Image(kGlyphSheetSize, kGlyphSheetSize, 3);
    fillPaper(gs.clean);

    // Top half: digits 0..9 in 2 rows x 5 columns
    for (int d = 0; d <= 9; ++d) {
        const int row = d / 5;
        const int col = d % 5;
        const cv::Mask mask = game::renderDigit(d, 2, 0); // 10x14
        const int ox = 8 + col * 20 + 4;
        const int oy = 6 + row * 24 + 4;
        stampMaskInk(gs.clean, mask, ox, oy, 22);
        gs.digits.push_back({d, ox - 3, oy - 3, mask.width + 6, mask.height + 6});
    }

    // Bottom half: 7 ml::Symbol classes in 2 rows x 4 columns
    const int nSyms = ml::symbolCount();
    for (int s = 0; s < nSyms; ++s) {
        const int row = s / 4;
        const int col = s % 4;
        sim::DeterministicRng rng(9001ULL + static_cast<std::uint64_t>(s) * 97ULL);
        ml::RenderParams rp;
        rp.cx = 11.0f;
        rp.cy = 11.0f;
        rp.r = 7.0f;
        rp.th = 1;
        rp.rot = 0.0f;
        rp.wobble = 0.35f;
        const cv::Mask mask = ml::renderSymbol(static_cast<ml::Symbol>(s), 22, rp, rng);
        const int ox = 8 + col * 24 + 1;
        const int oy = 56 + row * 26 + 1;
        stampMaskInk(gs.clean, mask, ox, oy, 22);
        gs.symbols.push_back({s, ox - 1, oy - 1, 24, 24});
    }
    return gs;
}

// ---------------------------------------------------------------------------
// Pipeline evaluation helpers
// ---------------------------------------------------------------------------

float quadArea(const cv::Quad& q) noexcept {
    const cv::Point pts[4] = {q.tl, q.tr, q.br, q.bl};
    float acc = 0.0f;
    for (int i = 0; i < 4; ++i) {
        const cv::Point& a = pts[i];
        const cv::Point& b = pts[(i + 1) & 3];
        acc += a.x * b.y - b.x * a.y;
    }
    return 0.5f * std::fabs(acc);
}

bool checkRectifiedQuality(const cv::Image& photo, const cv::Image& rectified) noexcept {
    if (rectified.width != kRectifiedSize || rectified.height != kRectifiedSize || rectified.data.empty()) {
        return false;
    }
    const cv::Quad q = cv::detectPaperQuad(photo);
    const float frameArea = static_cast<float>(photo.width * photo.height);
    if (quadArea(q) < 0.20f * frameArea) return false;

    float minLum = 255.0f;
    float maxLum = 0.0f;
    for (int y = 0; y < rectified.height; y += 2) {
        for (int x = 0; x < rectified.width; x += 2) {
            const float lum = rectified.luminance(x, y);
            minLum = std::min(minLum, lum);
            maxLum = std::max(maxLum, lum);
        }
    }
    return (maxLum - minLum) >= 35.0f;
}

cv::Image maskOutSymbolsAndRegion(const cv::Image& rectified,
                                  const std::vector<cv::SymbolInstance>& symbols,
                                  const CropBox& digRegion) {
    cv::Image cleaned = rectified;
    const auto paintWhite = [&](int x0, int y0, int x1, int y1) {
        const int lx = std::max(0, x0);
        const int ly = std::max(0, y0);
        const int hx = std::min(cleaned.width - 1, x1);
        const int hy = std::min(cleaned.height - 1, y1);
        for (int y = ly; y <= hy; ++y) {
            for (int x = lx; x <= hx; ++x) setRgb(cleaned, x, y, 250, 250, 250);
        }
    };
    for (const auto& sym : symbols) {
        paintWhite(sym.minX - 2, sym.minY - 2, sym.maxX + 2, sym.maxY + 2);
    }
    if (digRegion.w > 0 && digRegion.h > 0) {
        paintWhite(digRegion.x0, digRegion.y0, digRegion.x0 + digRegion.w, digRegion.y0 + digRegion.h);
    }
    return cleaned;
}

std::vector<world::Box> vectorizeToWallBoxes(const cv::Image& wallCanvas) {
    cv::RobustOptions rOpt;
    rOpt.illumRadius = 9;
    rOpt.deskew = false; // already perspective-rectified
    rOpt.suppressShadowEdges = true;
    rOpt.shadowProbe = 4;
    rOpt.shadowMinContrast = 14.0f;
    rOpt.vec.adaptiveRadius = 5;
    rOpt.vec.threshC = 10.0f;
    rOpt.vec.minComponentArea = 8;
    rOpt.vec.simplifyEps = 2.0f;
    rOpt.vec.gridSize = 8.0f;

    const std::vector<cv::Polyline> polys = cv::vectorizeWallsRobust(wallCanvas, rOpt);
    game::LevelSpec spec;
    spec.wallHeight = 3.0f;
    spec.wallThickness = 0.25f;
    spec.walls.reserve(polys.size());
    for (const auto& poly : polys) {
        game::Wall w;
        w.polyline.reserve(poly.size());
        for (const auto& pt : poly) w.polyline.push_back({pt.x * kWorldScale, 0.0f, pt.y * kWorldScale});
        spec.walls.push_back(std::move(w));
    }
    return game::convert(spec).wallBoxes;
}

cv::Mask cropBinarizedGlyph(const cv::Image& img, const CropBox& box, bool flattenPatch) {
    const int cx0 = std::clamp(box.x0, 0, img.width - 1);
    const int cy0 = std::clamp(box.y0, 0, img.height - 1);
    const int cx1 = std::clamp(box.x0 + box.w, cx0 + 1, img.width);
    const int cy1 = std::clamp(box.y0 + box.h, cy0 + 1, img.height);
    cv::Image patch(cx1 - cx0, cy1 - cy0, img.channels);
    for (int y = 0; y < patch.height; ++y) {
        for (int x = 0; x < patch.width; ++x) {
            for (int c = 0; c < patch.channels; ++c) {
                patch.set(x, y, c, img.at(cx0 + x, cy0 + y, c));
            }
        }
    }
    const cv::Image work = flattenPatch ? cv::flattenIllumination(patch, 7) : patch;
    cv::Mask m = cv::binarizeAdaptive(work, 5, 16.0f);
    cv::denoise(m, 3);
    return m;
}

struct SheetEval {
    cv::StageOutcome outcome;
    bool embeddedDigitMatched = false;
    std::vector<world::Box> wallBoxes;
};

SheetEval evaluateSheetUnderProfile(const BenchmarkSheet& sheet, const cv::PhotoStressProfile& profile,
                                    const ml::GlyphClassifier& digitClf) {
    SheetEval eval;
    eval.outcome.profileName = profile.name;

    const cv::Image stressed = cv::applyPhotoStress(sheet.clean, profile);

    // 1. Rectify (single pass via PhotoLevel::rectifyPhoto)
    const cv::Image rectified = game::rectifyPhoto(stressed, kRectifiedSize);
    eval.outcome.rectified = checkRectifiedQuality(stressed, rectified);

    // 2. Symbols
    game::PhotoLevelOptions photoOpt;
    photoOpt.rectifiedSize = kRectifiedSize;
    photoOpt.spawn.worldScale = kWorldScale;
    photoOpt.spawn.detect.minSaturation = 0.25f;
    photoOpt.spawn.detect.minArea = 12;
    photoOpt.spawn.detect.minConfidence = 0.30f;

    const std::vector<cv::SymbolInstance> rawSymbols = cv::detectSymbols(rectified, photoOpt.spawn.detect);
    const std::vector<game::EntitySpawn> spawns = game::placeSpawns(rawSymbols, photoOpt.spawn);

    bool hasPlayer = false;
    bool hasExit = false;
    for (const auto& sp : spawns) {
        if (sp.type == "player") hasPlayer = true;
        if (sp.type == "exit") hasExit = true;
    }
    eval.outcome.hasStartAndExit = hasPlayer && hasExit;

    // 3. Vectorize walls
    const cv::Image wallCanvas = maskOutSymbolsAndRegion(rectified, rawSymbols, sheet.embeddedDigit);
    eval.wallBoxes = vectorizeToWallBoxes(wallCanvas);
    eval.outcome.hasWalls = eval.wallBoxes.size() >= 4;

    // 4. Load -> Solver -> LevelRepair
    if (eval.outcome.rectified && eval.outcome.hasWalls && eval.outcome.hasStartAndExit) {
        game::SceneDescription desc;
        desc.wallBoxes = eval.wallBoxes;
        desc.spawns = spawns;
        const game::DungeonGame gm = game::loadGame(desc);

        game::SolveOptions solveOpt;
        solveOpt.cellSize = 0.5f;
        const game::SolveResult rawSolve = game::solve(gm, solveOpt);
        eval.outcome.solvableRaw = rawSolve.solvable;

        game::RepairOptions repOpt;
        repOpt.solve = solveOpt;
        repOpt.apply = true;
        const game::RepairResult rep = game::repairLevel(gm, repOpt);
        eval.outcome.solvableAfterRepair = rep.nowSolvable;
    }

    eval.outcome.failureStage = cv::classifyFailureStage(eval.outcome);

    // 5. Embedded digit recognition from the rectified sheet (flatten patch only)
    if (eval.outcome.rectified && sheet.embeddedDigit.w > 0) {
        const cv::Mask digMask = cropBinarizedGlyph(rectified, sheet.embeddedDigit, /*flattenPatch=*/true);
        const int predicted = game::recognizeDigit(digitClf, digMask, 12, 0.45f);
        eval.embeddedDigitMatched = (predicted == sheet.embeddedDigit.label);
    }

    return eval;
}

struct GlyphProfileScore {
    std::string profileName;
    int digitHits = 0;
    int digitTotal = 0;
    int symbolHits = 0;
    int symbolTotal = 0;
};

GlyphProfileScore evaluateGlyphSheetUnderProfile(const cv::PhotoStressProfile& profile,
                                                 const CombinedGlyphSheet& glyphSheet,
                                                 const ml::GlyphClassifier& digitClf,
                                                 const ml::HeuristicClassifier& symRec) {
    GlyphProfileScore score;
    score.profileName = profile.name;

    const cv::Image stressed = cv::applyPhotoStress(glyphSheet.clean, profile);
    const cv::Image rectified = game::rectifyPhoto(stressed, kGlyphSheetSize);
    const cv::Image flat = cv::flattenIllumination(rectified, 9);

    for (const auto& item : glyphSheet.digits) {
        const cv::Mask mask = cropBinarizedGlyph(flat, item, /*flattenPatch=*/false);
        const int pred = game::recognizeDigit(digitClf, mask, 12, 0.45f);
        ++score.digitTotal;
        if (pred == item.label) ++score.digitHits;
    }

    for (const auto& item : glyphSheet.symbols) {
        const cv::Mask mask = cropBinarizedGlyph(flat, item, /*flattenPatch=*/false);
        const auto pred = symRec.classifyGlyph(mask, 12, 0.40f);
        ++score.symbolTotal;
        if (pred.index == item.label) ++score.symbolHits;
    }

    return score;
}

// Fast deterministic digit classifier training (120 epochs converges cleanly on 0..9).
ml::GlyphClassifier trainFastDigitClassifier(int size = 12) {
    std::vector<std::vector<float>> feats;
    std::vector<int> targets;
    std::vector<std::string> names;
    feats.reserve(30);
    targets.reserve(30);
    names.reserve(10);
    for (int d = 0; d <= 9; ++d) {
        names.push_back(std::to_string(d));
        for (int s : {2, 3, 4}) {
            feats.push_back(ml::normalizeGlyph(game::renderDigit(d, s), size));
            targets.push_back(d);
        }
    }
    ml::GlyphClassifier model;
    model.train(feats, targets, names, 120, 0.5f, 1);
    return model;
}

} // namespace

int main() {
    const auto t0 = std::chrono::steady_clock::now();

    // -----------------------------------------------------------------------
    // 1. PhotoStress unit & determinism checks
    // -----------------------------------------------------------------------
    const std::vector<cv::PhotoStressProfile> profiles = cv::standardStressProfiles();
    CHECK(profiles.size() == 9);
    CHECK(profiles.front().name == "clean_baseline");

    // Empty image safety
    {
        const cv::Image empty;
        const cv::Image res = cv::applyPhotoStress(empty, profiles.back());
        CHECK(res.width == 0 && res.height == 0 && res.data.empty());
    }

    // FailureStage classification checks
    {
        cv::StageOutcome o;
        o.rectified = false;
        CHECK(cv::classifyFailureStage(o) == cv::FailureStage::Rectify);
        o.rectified = true;
        o.hasWalls = false;
        CHECK(cv::classifyFailureStage(o) == cv::FailureStage::Vectorize);
        o.hasWalls = true;
        o.hasStartAndExit = false;
        CHECK(cv::classifyFailureStage(o) == cv::FailureStage::Symbols);
        o.hasStartAndExit = true;
        o.solvableRaw = false;
        o.solvableAfterRepair = false;
        CHECK(cv::classifyFailureStage(o) == cv::FailureStage::Unsolvable);
        o.solvableAfterRepair = true;
        CHECK(cv::classifyFailureStage(o) == cv::FailureStage::None);
    }

    // Build benchmark sheets and train glyph recognizers once
    const std::vector<BenchmarkSheet> sheets = {
        makeSingleRoomSheet(),
        makeMultiRoomSheet(),
    };
    const CombinedGlyphSheet glyphSheet = makeCombinedGlyphSheet();
    const ml::GlyphClassifier digitClf = trainFastDigitClassifier(12);
    ml::HeuristicClassifier symRec;
    symRec.fitCanonical(8, 36, 12, 777);

    // Clean baseline is byte-identical; combined_phone is strictly deterministic
    {
        const cv::Image baseOut = cv::applyPhotoStress(sheets[0].clean, profiles[0]);
        CHECK(baseOut.data == sheets[0].clean.data);

        const cv::PhotoStressProfile& combined = profiles.back();
        const cv::Image runA = cv::applyPhotoStress(sheets[1].clean, combined);
        const cv::Image runB = cv::applyPhotoStress(sheets[1].clean, combined);
        CHECK(runA.width == runB.width && runA.height == runB.height && runA.data == runB.data);
        CHECK(runA.data != sheets[1].clean.data);
    }

    // -----------------------------------------------------------------------
    // 2. Full CV -> PhotoLevel -> Solver (+ LevelRepair) benchmark
    // -----------------------------------------------------------------------
    struct ProfileSummary {
        std::string name;
        int total = 0;
        int rectified = 0;
        int hasWalls = 0;
        int hasStartAndExit = 0;
        int solvableRaw = 0;
        int solvableRepaired = 0;
        int embeddedDigits = 0;
        int failRectify = 0;
        int failVectorize = 0;
        int failSymbols = 0;
        int failUnsolvable = 0;
    };

    std::vector<ProfileSummary> summaries;
    summaries.reserve(profiles.size());
    SheetEval lastCombinedMultiEval;

    int totalCases = 0;
    int totalRectified = 0;
    int totalWalls = 0;
    int totalSymbols = 0;
    int totalSolvableRaw = 0;
    int totalSolvableRepaired = 0;
    int totalEmbeddedDigits = 0;

    for (std::size_t pi = 0; pi < profiles.size(); ++pi) {
        const auto& prof = profiles[pi];
        ProfileSummary ps;
        ps.name = prof.name;
        for (std::size_t si = 0; si < sheets.size(); ++si) {
            const SheetEval ev = evaluateSheetUnderProfile(sheets[si], prof, digitClf);
            if (pi + 1 == profiles.size() && si == 1) lastCombinedMultiEval = ev;

            ++ps.total;
            ++totalCases;
            ps.rectified += ev.outcome.rectified ? 1 : 0;
            ps.hasWalls += ev.outcome.hasWalls ? 1 : 0;
            ps.hasStartAndExit += ev.outcome.hasStartAndExit ? 1 : 0;
            ps.solvableRaw += ev.outcome.solvableRaw ? 1 : 0;
            ps.solvableRepaired += ev.outcome.solvableAfterRepair ? 1 : 0;
            ps.embeddedDigits += ev.embeddedDigitMatched ? 1 : 0;

            totalRectified += ev.outcome.rectified ? 1 : 0;
            totalWalls += ev.outcome.hasWalls ? 1 : 0;
            totalSymbols += ev.outcome.hasStartAndExit ? 1 : 0;
            totalSolvableRaw += ev.outcome.solvableRaw ? 1 : 0;
            totalSolvableRepaired += ev.outcome.solvableAfterRepair ? 1 : 0;
            totalEmbeddedDigits += ev.embeddedDigitMatched ? 1 : 0;

            switch (ev.outcome.failureStage) {
                case cv::FailureStage::None: break;
                case cv::FailureStage::Rectify: ++ps.failRectify; break;
                case cv::FailureStage::Vectorize: ++ps.failVectorize; break;
                case cv::FailureStage::Symbols: ++ps.failSymbols; break;
                case cv::FailureStage::Unsolvable: ++ps.failUnsolvable; break;
            }
        }
        summaries.push_back(ps);
    }

    // -----------------------------------------------------------------------
    // 3. Stage-attribution & LevelRepair rescue + PhotoLevel::loadPhotoGame + repeatability
    // -----------------------------------------------------------------------
    {
        // Unrectifiable dark frame -> FailureStage::Rectify
        BenchmarkSheet dark;
        dark.name = "dark_unrectifiable";
        dark.clean = cv::Image(kSheetSize, kSheetSize, 3);
        const SheetEval darkEval = evaluateSheetUnderProfile(dark, profiles[0], digitClf);
        CHECK(darkEval.outcome.failureStage == cv::FailureStage::Rectify);

        // Walls-only sheet without colored markers -> FailureStage::Symbols
        BenchmarkSheet noSym;
        noSym.name = "walls_only";
        noSym.clean = cv::Image(kSheetSize, kSheetSize, 3);
        fillPaper(noSym.clean);
        drawWallSegment(noSym.clean, 8, 8, 87, 8);
        drawWallSegment(noSym.clean, 8, 87, 87, 87);
        drawWallSegment(noSym.clean, 8, 8, 8, 87);
        drawWallSegment(noSym.clean, 87, 8, 87, 87);
        const SheetEval noSymEval = evaluateSheetUnderProfile(noSym, profiles[0], digitClf);
        CHECK(noSymEval.outcome.rectified && noSymEval.outcome.hasWalls && !noSymEval.outcome.hasStartAndExit);
        CHECK(noSymEval.outcome.failureStage == cv::FailureStage::Symbols);

        // Sealed-room sheet under combined_phone -> raw unsolvable, rescued by LevelRepair
        const BenchmarkSheet sealed = makeSealedRoomSheet();
        const cv::PhotoStressProfile& combined = profiles.back();
        const SheetEval sealedEval = evaluateSheetUnderProfile(sealed, combined, digitClf);
        CHECK(sealedEval.outcome.rectified);
        CHECK(sealedEval.outcome.hasWalls);
        CHECK(sealedEval.outcome.hasStartAndExit);
        CHECK(!sealedEval.outcome.solvableRaw);
        CHECK(sealedEval.outcome.solvableAfterRepair);
        CHECK(sealedEval.outcome.failureStage == cv::FailureStage::None);

        // Directly exercise PhotoLevel::loadPhotoGame on combined_phone multi-room capture
        const cv::Image stressedMulti = cv::applyPhotoStress(sheets[1].clean, combined);
        game::PhotoLevelOptions photoOpt;
        photoOpt.rectifiedSize = kRectifiedSize;
        photoOpt.spawn.worldScale = kWorldScale;
        photoOpt.spawn.detect.minArea = 12;
        const game::DungeonGame loaded =
            game::loadPhotoGame(stressedMulti, photoOpt, lastCombinedMultiEval.wallBoxes);
        CHECK(loaded.hasExit);
        CHECK(loaded.totalCoins == 1);
        CHECK(loaded.enemies.size() == 1);
        CHECK(game::solve(loaded).solvable);

        // Deterministic repeatability on full pipeline
        const SheetEval repeatEval = evaluateSheetUnderProfile(sheets[1], combined, digitClf);
        CHECK(repeatEval.outcome.rectified == lastCombinedMultiEval.outcome.rectified);
        CHECK(repeatEval.outcome.hasWalls == lastCombinedMultiEval.outcome.hasWalls);
        CHECK(repeatEval.outcome.hasStartAndExit == lastCombinedMultiEval.outcome.hasStartAndExit);
        CHECK(repeatEval.outcome.solvableRaw == lastCombinedMultiEval.outcome.solvableRaw);
        CHECK(repeatEval.outcome.solvableAfterRepair == lastCombinedMultiEval.outcome.solvableAfterRepair);
        CHECK(repeatEval.outcome.failureStage == lastCombinedMultiEval.outcome.failureStage);
        CHECK(repeatEval.embeddedDigitMatched == lastCombinedMultiEval.embeddedDigitMatched);
    }

    // -----------------------------------------------------------------------
    // 4. Glyph-ML stress benchmark (digits 0..9 + 7-class symbols)
    // -----------------------------------------------------------------------
    std::vector<GlyphProfileScore> glyphScores;
    glyphScores.reserve(profiles.size());
    int totalDigitHits = 0, totalDigitCases = 0;
    int totalSymbolHits = 0, totalSymbolCases = 0;
    for (const auto& prof : profiles) {
        const GlyphProfileScore gs = evaluateGlyphSheetUnderProfile(prof, glyphSheet, digitClf, symRec);
        totalDigitHits += gs.digitHits;
        totalDigitCases += gs.digitTotal;
        totalSymbolHits += gs.symbolHits;
        totalSymbolCases += gs.symbolTotal;
        glyphScores.push_back(gs);
    }

    // -----------------------------------------------------------------------
    // 5. Print crisp per-profile & per-stage attribution tables
    // -----------------------------------------------------------------------
    std::printf("\n=== Real-Photo CV-to-Solver Benchmark (%zu profiles x %zu sheets = %d cases) ===\n",
                profiles.size(), sheets.size(), totalCases);
    std::printf("%-18s | %7s | %9s | %7s | %8s | %8s | %6s | %s\n",
                "Profile", "Rectify", "Vectorize", "Symbols", "SolvRaw", "SolvRep", "Digits", "Failures");
    std::printf("-------------------+---------+-----------+---------+----------+----------+--------+--------------------\n");
    for (const auto& ps : summaries) {
        std::string failStr = "None";
        if (ps.failRectify || ps.failVectorize || ps.failSymbols || ps.failUnsolvable) {
            failStr.clear();
            auto append = [&](const char* tag, int n) {
                if (n <= 0) return;
                if (!failStr.empty()) failStr += ",";
                failStr += std::string(tag) + ":" + std::to_string(n);
            };
            append("Rect", ps.failRectify);
            append("Vec", ps.failVectorize);
            append("Sym", ps.failSymbols);
            append("Unsolv", ps.failUnsolvable);
        }
        std::printf("%-18s |   %d/%d   |    %d/%d    |   %d/%d   |   %d/%d    |   %d/%d    |  %d/%d   | %s\n",
                    ps.name.c_str(), ps.rectified, ps.total, ps.hasWalls, ps.total, ps.hasStartAndExit,
                    ps.total, ps.solvableRaw, ps.total, ps.solvableRepaired, ps.total, ps.embeddedDigits,
                    ps.total, failStr.c_str());
    }
    std::printf("-------------------+---------+-----------+---------+----------+----------+--------+--------------------\n");
    std::printf("%-18s |  %2d/%-2d  |   %2d/%-2d   |  %2d/%-2d  |  %2d/%-2d   |  %2d/%-2d   | %2d/%-2d  |\n",
                "TOTAL", totalRectified, totalCases, totalWalls, totalCases, totalSymbols, totalCases,
                totalSolvableRaw, totalCases, totalSolvableRepaired, totalCases, totalEmbeddedDigits,
                totalCases);

    std::printf("\n=== Real-Photo Glyph-ML Stress Benchmark ===\n");
    std::printf("%-18s | %12s | %13s\n", "Profile", "Digits(0-9)", "Symbols(7-cls)");
    std::printf("-------------------+--------------+---------------\n");
    for (const auto& gs : glyphScores) {
        std::printf("%-18s |    %2d/%-2d     |     %2d/%-2d\n",
                    gs.profileName.c_str(), gs.digitHits, gs.digitTotal, gs.symbolHits, gs.symbolTotal);
    }
    std::printf("-------------------+--------------+---------------\n");
    std::printf("%-18s |   %3d/%-3d    |    %3d/%-3d\n",
                "TOTAL", totalDigitHits, totalDigitCases, totalSymbolHits, totalSymbolCases);

    // -----------------------------------------------------------------------
    // 6. Realistic regression gates
    // -----------------------------------------------------------------------
    const double rectifyRate = static_cast<double>(totalRectified) / totalCases;
    const double vectorizeRate = static_cast<double>(totalWalls) / totalCases;
    const double symbolRate = static_cast<double>(totalSymbols) / totalCases;
    const double solvableRawRate = static_cast<double>(totalSolvableRaw) / totalCases;
    const double solvableRepRate = static_cast<double>(totalSolvableRepaired) / totalCases;
    const double digitAcc = static_cast<double>(totalDigitHits) / totalDigitCases;
    const double symAcc = static_cast<double>(totalSymbolHits) / totalSymbolCases;

    // Clean baseline must be 100% across every stage
    CHECK(summaries[0].rectified == summaries[0].total);
    CHECK(summaries[0].hasWalls == summaries[0].total);
    CHECK(summaries[0].hasStartAndExit == summaries[0].total);
    CHECK(summaries[0].solvableRaw == summaries[0].total);
    CHECK(summaries[0].solvableRepaired == summaries[0].total);
    CHECK(glyphScores[0].digitHits == glyphScores[0].digitTotal);
    CHECK(glyphScores[0].symbolHits == glyphScores[0].symbolTotal);

    // Overall CV-to-Solver stress pass-rate gates
    CHECK(rectifyRate >= 0.90);
    CHECK(vectorizeRate >= 0.85);
    CHECK(symbolRate >= 0.85);
    CHECK(solvableRawRate >= 0.75);
    CHECK(solvableRepRate >= solvableRawRate);
    CHECK(solvableRepRate >= 0.80);

    // Glyph-ML stress accuracy gates
    CHECK(digitAcc >= 0.85);
    CHECK(symAcc >= 0.80);

    const auto t1 = std::chrono::steady_clock::now();
    const double elapsedMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    std::printf("\n[summary] rectify=%.1f%% vec=%.1f%% sym=%.1f%% solvRaw=%.1f%% solvRep=%.1f%% "
                "digitML=%.1f%% symML=%.1f%% (%.1f ms)\n",
                rectifyRate * 100.0, vectorizeRate * 100.0, symbolRate * 100.0,
                solvableRawRate * 100.0, solvableRepRate * 100.0, digitAcc * 100.0,
                symAcc * 100.0, elapsedMs);

    if (g_failures == 0) {
        std::printf("test_real_photo_benchmark: all checks passed\n");
        return 0;
    }
    std::printf("test_real_photo_benchmark: %d check(s) failed\n", g_failures);
    return 1;
}
