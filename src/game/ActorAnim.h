#pragma once

#include "game/DungeonGame.h"

namespace IKore::game {

enum class ActorClip { Idle, Run, Attack, Flee, Win, Lose };

inline const char* clipName(ActorClip clip) noexcept {
    switch (clip) {
        case ActorClip::Idle: return "idle";
        case ActorClip::Run: return "run";
        case ActorClip::Attack: return "attack";
        case ActorClip::Flee: return "flee";
        case ActorClip::Win: return "win";
        case ActorClip::Lose: return "lose";
    }
    return "idle";
}

inline ActorClip playerClip(bool moving, GameStatus status) noexcept {
    if (status == GameStatus::Won) return ActorClip::Win;
    if (status == GameStatus::Lost) return ActorClip::Lose;
    return moving ? ActorClip::Run : ActorClip::Idle;
}

inline ActorClip enemyClip(EnemyBehavior behavior, bool moving, GameStatus status) noexcept {
    if (status != GameStatus::Playing) return ActorClip::Idle;
    if (behavior == EnemyBehavior::Ranged) return ActorClip::Attack;
    if (!moving) return ActorClip::Idle;
    return behavior == EnemyBehavior::Flee ? ActorClip::Flee : ActorClip::Run;
}

struct Crossfade {
    ActorClip current = ActorClip::Idle;
    ActorClip target = ActorClip::Idle;
    float blend = 1.0f;
    float duration = 0.25f;

    void retarget(ActorClip next) noexcept {
        if (next == target) return;
        current = target;
        target = next;
        blend = 0.0f;
    }

    void update(float dt) noexcept {
        if (blend >= 1.0f) return;
        if (duration <= 0.0f || (blend += dt / duration) >= 1.0f) {
            blend = 1.0f;
            current = target;
        }
    }

    bool blending() const noexcept { return blend < 1.0f && current != target; }
    float targetWeight() const noexcept { return blend; }
};

struct ActorAnimator {
    Crossfade cf;

    void setDuration(float d) noexcept { cf.duration = d; }

    void drivePlayer(bool moving, GameStatus status, float dt) noexcept {
        cf.retarget(playerClip(moving, status));
        cf.update(dt);
    }

    void driveEnemy(EnemyBehavior behavior, bool moving, GameStatus status, float dt) noexcept {
        cf.retarget(enemyClip(behavior, moving, status));
        cf.update(dt);
    }

    ActorClip currentClip() const noexcept { return cf.current; }
    ActorClip targetClip() const noexcept { return cf.target; }
    float blend() const noexcept { return cf.blend; }
    bool blending() const noexcept { return cf.blending(); }
};

} // namespace IKore::game
