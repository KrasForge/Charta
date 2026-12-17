#pragma once

#include "game/DoodleScene.h"
#include "game/DungeonGame.h"
#include "game/GhostReplay.h"
#include "game/LevelFormat.h"

#include <string>

namespace IKore::game {

struct RaceStanding {
    float progress = 0.0f;
    bool finished = false;
    bool won = false;
    int finishTick = -1;
};

class GhostRace {
public:
    GhostRace(const std::string& levelJson, const RunTrace& ghostTrace, float dt)
        : ghost_(levelJson, ghostTrace), dt_(dt) {
        LevelSpec spec;
        if (fromLevelJson(levelJson, spec) && ghost_.valid()) {
            live_ = loadGame(convert(spec));
            valid_ = true;
        }
    }

    static GhostRace fromShare(const std::string& levelJson, const std::string& share, float dt) {
        const GhostImport decoded = decodeGhost(share, levelJson);
        if (!decoded.ok) return GhostRace{};
        return GhostRace(levelJson, decoded.trace, dt);
    }

    bool valid() const noexcept { return valid_; }
    int tick() const noexcept { return tick_; }

    bool finished() const noexcept {
        if (!valid_) return true;
        if (live_.won() || ghost_.game().won()) return true;
        return live_.status != GameStatus::Playing && ghost_.finished();
    }

    bool step(const GameInput& liveInput) {
        if (finished()) return false;
        if (live_.status == GameStatus::Playing) {
            live_.update(liveInput, dt_);
            if (live_.won() && liveWinTick_ < 0) liveWinTick_ = tick_ + 1;
        }
        ghost_.step();
        if (ghost_.game().won() && ghostWinTick_ < 0) ghostWinTick_ = tick_ + 1;
        ++tick_;
        return true;
    }

    ecs::Vec3 livePosition() const noexcept { return live_.playerPosition; }
    ecs::Vec3 ghostPosition() const noexcept { return ghost_.position(); }

    RaceStanding liveStanding() const noexcept { return buildStanding(live_, liveWinTick_); }
    RaceStanding ghostStanding() const noexcept { return buildStanding(ghost_.game(), ghostWinTick_); }

    float lead() const noexcept { return liveStanding().progress - ghostStanding().progress; }

    // 1 = live ahead, -1 = ghost ahead, 0 = tie.
    int leader() const noexcept {
        const float delta = lead();
        if (delta > 1e-4f) return 1;
        if (delta < -1e-4f) return -1;
        return 0;
    }

    // 1 = live win, -1 = ghost win, 0 = tie/undecided.
    int winner() const noexcept {
        if (liveWinTick_ >= 0 && ghostWinTick_ >= 0) {
            if (liveWinTick_ < ghostWinTick_) return 1;
            if (ghostWinTick_ < liveWinTick_) return -1;
            return 0;
        }
        if (liveWinTick_ >= 0) return 1;
        if (ghostWinTick_ >= 0) return -1;
        return leader();
    }

private:
    GhostRace() : ghost_("", RunTrace{}), dt_(1.0f / 60.0f) {}

    static RaceStanding buildStanding(const DungeonGame& g, int winTick) noexcept {
        return {detail::raceProgress(g), g.status != GameStatus::Playing, g.won(), winTick};
    }

    DungeonGame live_;
    GhostPlayback ghost_;
    float dt_;
    bool valid_ = false;
    int tick_ = 0;
    int liveWinTick_ = -1;
    int ghostWinTick_ = -1;
};

} // namespace IKore::game
