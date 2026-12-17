#pragma once

namespace IKore::game {

struct StarConfig {
    double three = 1.20;
    double two = 2.00;
    double cellSize = 0.5;
    double playerSpeed = 4.0;
};

inline double parTime(int par, const StarConfig& cfg = {}) {
    if (par <= 0 || cfg.playerSpeed <= 0.0) return 0.0;
    return (static_cast<double>(par) * cfg.cellSize) / cfg.playerSpeed;
}

inline int starsForClear(double clearTime, int par, const StarConfig& cfg = {}) {
    const double target = parTime(par, cfg);
    if (target <= 0.0 || clearTime <= 0.0) return 0;
    const double pace = clearTime / target;
    if (pace <= cfg.three) return 3;
    if (pace <= cfg.two) return 2;
    return 1;
}

} // namespace IKore::game
