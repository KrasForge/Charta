#pragma once

#include "game/Solver.h"

#include <string>

namespace IKore::game {

struct FairnessResult {
    bool fair = false;
    int par = -1;
    int totalCoins = 0;
    int reachableCoins = 0;
    bool exitReachable = false;
    int unreachableObjectives = 0;
    std::string reason;
};

inline FairnessResult checkLevelFairness(const std::string& levelJson, const SolveOptions& opt = {}) {
    FairnessResult res;
    LevelSpec spec;
    if (!fromLevelJson(levelJson, spec)) {
        res.reason = "unparseable level";
        return res;
    }
    const SolveResult solved = solve(loadGame(convert(spec)), opt);
    res.par = solved.par;
    res.totalCoins = solved.totalCoins;
    res.reachableCoins = solved.reachableCoins;
    res.exitReachable = solved.exitReachable;
    res.unreachableObjectives = solved.unreachableObjectives;
    if (!solved.solvable) {
        res.reason = solved.exitReachable ? "unreachable coin(s)" : "exit unreachable";
        return res;
    }
    res.fair = true;
    return res;
}

} // namespace IKore::game
