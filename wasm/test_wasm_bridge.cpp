#include "charta_wasm_api.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace IKore;

namespace {

int g_failures = 0;

#define CHECK(cond)                                                \
    do {                                                           \
        if (!(cond)) {                                             \
            std::printf("FAIL (line %d): %s\n", __LINE__, #cond);  \
            ++g_failures;                                          \
        }                                                          \
    } while (0)

bool parseObj(const std::string& json, charta_internal::JsonValue& out) {
    return charta_internal::parseJson(json, out, true) && out.isObj();
}

// Canonical deterministic fixture shared with wasm/smoke_test.mjs for native-vs-WASM parity.
std::string makeCanonicalLevelJson() {
    game::LevelSpec spec;
    spec.wallHeight = 3.0f;
    spec.wallThickness = 0.2f;
    spec.walls.push_back(game::Wall{{{-2.0f, 0.0f, -2.0f}, {8.0f, 0.0f, -2.0f}}});
    spec.walls.push_back(game::Wall{{{-2.0f, 0.0f, 2.0f}, {8.0f, 0.0f, 2.0f}}});
    spec.symbols.push_back(game::Symbol{"player", {0.0f, 0.0f, 0.0f}, 0.0f});
    spec.symbols.push_back(game::Symbol{"coin", {3.0f, 0.0f, 0.0f}, 0.0f});
    spec.symbols.push_back(game::Symbol{"exit", {6.0f, 0.0f, 0.0f}, 0.0f});
    return game::toLevelJson(spec);
}

// Unsolvable fixture: coin is sealed inside a walled enclosure.
std::string makeBlockedLevelJson() {
    game::LevelSpec spec;
    spec.wallHeight = 3.0f;
    spec.wallThickness = 0.2f;
    spec.walls.push_back(game::Wall{
        {{2.0f, 0.0f, -1.0f}, {4.0f, 0.0f, -1.0f}, {4.0f, 0.0f, 1.0f}, {2.0f, 0.0f, 1.0f}, {2.0f, 0.0f, -1.0f}},
    });
    spec.symbols.push_back(game::Symbol{"player", {0.0f, 0.0f, 0.0f}, 0.0f});
    spec.symbols.push_back(game::Symbol{"coin", {3.0f, 0.0f, 0.0f}, 0.0f});
    spec.symbols.push_back(game::Symbol{"exit", {0.0f, 0.0f, 4.0f}, 0.0f});
    return game::toLevelJson(spec);
}

std::string makeCanonicalGhostShare(const std::string& levelJson) {
    game::RunTrace trace;
    trace.dt = 1.0 / 60.0;
    trace.inputs.assign(120, game::GameInput{1.0f, 0.0f});
    return game::encodeGhost(levelJson, trace);
}

void fillSquareRgb(cv::Image& img, int x0, int y0, int side, int r, int g, int b) {
    for (int y = y0; y < y0 + side; ++y) {
        for (int x = x0; x < x0 + side; ++x) {
            if (!img.inBounds(x, y)) continue;
            img.set(x, y, 0, static_cast<std::uint8_t>(r));
            img.set(x, y, 1, static_cast<std::uint8_t>(g));
            img.set(x, y, 2, static_cast<std::uint8_t>(b));
        }
    }
}

std::vector<std::uint8_t> makeSyntheticPhotoRgba(int& outW, int& outH) {
    // 80x80 white drawing with green player, yellow coin, blue exit, and a dark wall bar.
    cv::Image flat(80, 80, 3);
    for (int y = 0; y < 80; ++y) {
        for (int x = 0; x < 80; ++x) {
            flat.set(x, y, 0, 255);
            flat.set(x, y, 1, 255);
            flat.set(x, y, 2, 255);
        }
    }
    // Dark wall bar across the middle-left (leaves plenty of room around it).
    for (int y = 36; y <= 40; ++y) {
        for (int x = 10; x <= 42; ++x) {
            flat.set(x, y, 0, 20);
            flat.set(x, y, 1, 20);
            flat.set(x, y, 2, 20);
        }
    }
    fillSquareRgb(flat, 10, 10, 14, 0, 200, 0);   // green  -> player
    fillSquareRgb(flat, 54, 10, 14, 220, 220, 0); // yellow -> coin
    fillSquareRgb(flat, 54, 54, 14, 0, 0, 220);   // blue   -> exit

    // Warp onto an angled convex quad over a dark desk background.
    outW = 200;
    outH = 200;
    std::vector<std::uint8_t> rgba(static_cast<std::size_t>(outW) * static_cast<std::size_t>(outH) * 4u, 255);
    const cv::Point quad[4] = {{38, 30}, {166, 50}, {152, 178}, {30, 158}};
    const cv::Point flatCorners[4] = {{0, 0}, {80, 0}, {80, 80}, {0, 80}};
    const cv::Mat3 photoToFlat = cv::computeHomography(quad, flatCorners);

    for (int y = 0; y < outH; ++y) {
        for (int x = 0; x < outW; ++x) {
            const std::size_t idx = (static_cast<std::size_t>(y) * outW + x) * 4u;
            const cv::Point p = cv::applyHomography(photoToFlat, static_cast<float>(x), static_cast<float>(y));
            if (p.x >= 0.0f && p.x < 80.0f && p.y >= 0.0f && p.y < 80.0f) {
                rgba[idx + 0] = cv::clampByte(flat.sample(p.x, p.y, 0));
                rgba[idx + 1] = cv::clampByte(flat.sample(p.x, p.y, 1));
                rgba[idx + 2] = cv::clampByte(flat.sample(p.x, p.y, 2));
                rgba[idx + 3] = 255;
            } else {
                rgba[idx + 0] = 24;
                rgba[idx + 1] = 26;
                rgba[idx + 2] = 22;
                rgba[idx + 3] = 255;
            }
        }
    }
    return rgba;
}

void testVerticalSlice() {
    const std::string s1 = wasm::verticalSliceSummary();
    const std::string s2 = wasm::verticalSliceSummary();
    CHECK(s1 == s2);

    charta_internal::JsonValue root;
    CHECK(parseObj(s1, root));
    CHECK(root.at("ok").boolean);
    CHECK(root.at("agents").asNum() == 16.0);
    CHECK(root.at("arrived").asNum() == 16.0);
    CHECK(root.at("replayedArrived").asNum() == 16.0);
    CHECK(root.at("rewoundArrived").asNum() <= root.at("arrived").asNum());
    CHECK(root.at("matches").boolean);
}

void testSolveAndRepair() {
    const std::string solvableJson = makeCanonicalLevelJson();
    charta_internal::JsonValue res;
    CHECK(parseObj(wasm::solveLevelJson(solvableJson), res));
    CHECK(res.at("ok").boolean);
    CHECK(res.at("solvable").boolean);
    CHECK(res.at("par").asNum() > 0.0);
    CHECK(res.at("totalCoins").asNum() == 1.0);
    CHECK(res.at("reachableCoins").asNum() == 1.0);
    CHECK(res.at("exitReachable").boolean);

    // Invalid JSON rejected cleanly.
    charta_internal::JsonValue bad;
    CHECK(parseObj(wasm::solveLevelJson("{not valid json"), bad));
    CHECK(!bad.at("ok").boolean);
    CHECK(!bad.at("solvable").boolean);
    CHECK(bad.at("par").asNum() == -1.0);

    // Blocked level is unsolvable before repair, solvable after repair.
    const std::string blockedJson = makeBlockedLevelJson();
    charta_internal::JsonValue blockedSolve;
    CHECK(parseObj(wasm::solveLevelJson(blockedJson), blockedSolve));
    CHECK(blockedSolve.at("ok").boolean);
    CHECK(!blockedSolve.at("solvable").boolean);
    CHECK(blockedSolve.at("reachableCoins").asNum() == 0.0);
    CHECK(blockedSolve.at("exitReachable").boolean);

    charta_internal::JsonValue repaired;
    CHECK(parseObj(wasm::repairLevelJson(blockedJson), repaired));
    CHECK(repaired.at("ok").boolean);
    CHECK(repaired.at("repaired").boolean);
    CHECK(!repaired.at("wasSolvable").boolean);
    CHECK(repaired.at("nowSolvable").boolean);
    CHECK(repaired.at("edits").asNum() >= 1.0);
    CHECK(repaired.at("par").asNum() > 0.0);

    const std::string fixedJson = repaired.at("levelJson").asStr();
    CHECK(!fixedJson.empty());
    charta_internal::JsonValue fixedSolve;
    CHECK(parseObj(wasm::solveLevelJson(fixedJson), fixedSolve));
    CHECK(fixedSolve.at("ok").boolean);
    CHECK(fixedSolve.at("solvable").boolean);
    CHECK(fixedSolve.at("par").asNum() == repaired.at("par").asNum());

    // Repairing an already solvable level makes no edits.
    charta_internal::JsonValue noopRepair;
    CHECK(parseObj(wasm::repairLevelJson(solvableJson), noopRepair));
    CHECK(noopRepair.at("ok").boolean);
    CHECK(!noopRepair.at("repaired").boolean);
    CHECK(noopRepair.at("wasSolvable").boolean);
    CHECK(noopRepair.at("nowSolvable").boolean);
    CHECK(noopRepair.at("edits").asNum() == 0.0);
}

void testShareRoundTrip() {
    const std::string levelJson = makeCanonicalLevelJson();
    const std::string share = wasm::encodeShareCode(levelJson);
    CHECK(share.compare(0, 8, "DDL1:DD-") == 0);

    charta_internal::JsonValue decoded;
    CHECK(parseObj(wasm::decodeShareCode(share), decoded));
    CHECK(decoded.at("ok").boolean);
    CHECK(decoded.at("code").asStr().compare(0, 3, "DD-") == 0);
    CHECK(decoded.at("levelJson").asStr() == levelJson);

    // Tampered share code must fail verification.
    std::string tampered = share;
    tampered.back() = (tampered.back() == 'A') ? 'B' : 'A';
    charta_internal::JsonValue bad;
    CHECK(parseObj(wasm::decodeShareCode(tampered), bad));
    CHECK(!bad.at("ok").boolean);
}

void testSessionAndGhostReplay() {
    const std::string levelJson = makeCanonicalLevelJson();

    wasm::WasmDungeonSession session;
    CHECK(!session.isLoaded());
    CHECK(session.status() == "unloaded");
    CHECK(!session.step(1.0f, 0.0f, 1.0f / 60.0f));
    CHECK(!session.loadFromLevelJson("invalid"));
    CHECK(session.loadFromLevelJson(levelJson));
    CHECK(session.isLoaded());
    CHECK(session.status() == "playing");
    const std::string initialDigest = session.stateDigest();
    CHECK(initialDigest.size() == 16);

    const float dt = static_cast<float>(1.0 / 60.0);
    int steps = 0;
    while (steps < 120 && session.step(1.0f, 0.0f, dt)) {
        ++steps;
    }
    CHECK(steps > 0 && steps < 120);
    CHECK(session.status() == "won");
    const std::string finalDigest = session.stateDigest();
    CHECK(finalDigest != initialDigest);

    charta_internal::JsonValue st;
    CHECK(parseObj(session.stateJson(), st));
    CHECK(st.at("loaded").boolean);
    CHECK(st.at("status").asStr() == "won");
    CHECK(st.at("coinsCollected").asNum() == 1.0);
    CHECK(st.at("totalCoins").asNum() == 1.0);
    CHECK(st.at("stateDigest").asStr() == finalDigest);

    // Independent session stepped identically produces identical digest.
    wasm::WasmDungeonSession twin;
    CHECK(twin.loadFromLevelJson(levelJson));
    for (int i = 0; i < steps; ++i) CHECK(twin.step(1.0f, 0.0f, dt));
    CHECK(twin.stateDigest() == finalDigest);

    // Ghost replay verification matches the session digest and step count.
    const std::string ghostShare = makeCanonicalGhostShare(levelJson);
    CHECK(ghostShare.compare(0, 8, "DDG1:DD-") == 0);

    charta_internal::JsonValue ghostRes;
    CHECK(parseObj(wasm::verifyGhostReplay(levelJson, ghostShare), ghostRes));
    CHECK(ghostRes.at("ok").boolean);
    CHECK(ghostRes.at("valid").boolean);
    CHECK(ghostRes.at("won").boolean);
    CHECK(ghostRes.at("status").asStr() == "won");
    CHECK(static_cast<int>(ghostRes.at("steps").asNum()) == steps);
    CHECK(ghostRes.at("stateDigest").asStr() == finalDigest);

    // Tampered ghost fails verification.
    std::string badGhost = ghostShare;
    badGhost.back() = (badGhost.back() == 'A') ? 'B' : 'A';
    charta_internal::JsonValue badGhostRes;
    CHECK(parseObj(wasm::verifyGhostReplay(levelJson, badGhost), badGhostRes));
    CHECK(!badGhostRes.at("ok").boolean);
    CHECK(!badGhostRes.at("valid").boolean);
}

void testPhotoPipeline() {
    int w = 0, h = 0;
    const std::vector<std::uint8_t> rgba = makeSyntheticPhotoRgba(w, h);

    charta_internal::JsonValue res;
    CHECK(parseObj(wasm::photoRgbaToLevel(rgba, w, h), res));
    CHECK(res.at("ok").boolean);
    CHECK(res.at("symbols").asNum() >= 3.0);
    CHECK(res.at("solvable").boolean);
    CHECK(res.at("par").asNum() > 0.0);

    game::LevelSpec parsed;
    CHECK(game::fromLevelJson(res.at("levelJson").asStr(), parsed));
    CHECK(parsed.symbols.size() >= 3);

    // Invalid buffer size rejected cleanly.
    charta_internal::JsonValue bad;
    CHECK(parseObj(wasm::photoRgbaToLevel(rgba.data(), 16, w, h), bad));
    CHECK(!bad.at("ok").boolean);
}

int printParityJson() {
    const std::string levelJson = makeCanonicalLevelJson();
    const std::string shareCode = wasm::encodeShareCode(levelJson);
    const std::string ghostShare = makeCanonicalGhostShare(levelJson);
    const std::string vsSummary = wasm::verticalSliceSummary();
    const std::string solveSummary = wasm::solveLevelJson(levelJson);
    const std::string ghostSummary = wasm::verifyGhostReplay(levelJson, ghostShare);

    wasm::WasmDungeonSession session;
    session.loadFromLevelJson(levelJson);
    const float dt = static_cast<float>(1.0 / 60.0);
    int steps = 0;
    while (steps < 120 && session.step(1.0f, 0.0f, dt)) {
        ++steps;
    }

    std::printf("{\"levelJson\":%s,\"shareCode\":%s,\"ghostShare\":%s,"
                "\"verticalSlice\":%s,\"solve\":%s,\"ghost\":%s,"
                "\"sessionSteps\":%d,\"sessionStatus\":%s,\"sessionDigest\":%s}\n",
                wasm::detail::strJson(levelJson).c_str(),
                wasm::detail::strJson(shareCode).c_str(),
                wasm::detail::strJson(ghostShare).c_str(),
                vsSummary.c_str(),
                solveSummary.c_str(),
                ghostSummary.c_str(),
                steps,
                wasm::detail::strJson(session.status()).c_str(),
                wasm::detail::strJson(session.stateDigest()).c_str());
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    if (argc >= 2 && std::strcmp(argv[1], "--parity-json") == 0) {
        return printParityJson();
    }

    testVerticalSlice();
    testSolveAndRepair();
    testShareRoundTrip();
    testSessionAndGhostReplay();
    testPhotoPipeline();

    if (g_failures == 0) {
        std::printf("test_wasm_bridge: all checks passed.\n");
        return 0;
    }
    std::printf("test_wasm_bridge: %d check(s) failed.\n", g_failures);
    return 1;
}
