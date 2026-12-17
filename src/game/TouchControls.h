#pragma once

#include "game/DungeonGame.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace IKore::platform {

struct TouchPoint {
    float x = 0.0f;
    float y = 0.0f;
    bool down = false;
    int id = 0;
};

// Screen +Y is down, so dragging up (dy < 0) produces forward (-Z) GameInput.
inline game::GameInput joystickInput(float originX, float originY, float touchX, float touchY,
                                     float radius, float deadzone = 0.15f) {
    if (radius <= 0.0f || deadzone >= 1.0f) return {};
    const float dx = touchX - originX;
    const float dy = touchY - originY;
    const float dist = std::sqrt(dx * dx + dy * dy);
    const float inner = deadzone * radius;
    if (dist <= inner || dist <= 0.0f) return {};
    const float strength = (std::min(dist, radius) - inner) / (radius - inner);
    const float factor = strength / dist;
    return {dx * factor, dy * factor};
}

class FloatingJoystick {
public:
    explicit FloatingJoystick(float radius = 120.0f, float deadzone = 0.15f)
        : radius_(radius), deadzone_(deadzone) {}

    void setFixedOrigin(float x, float y) {
        originX_ = x;
        originY_ = y;
        active_ = true;
        fixed_ = true;
    }

    void onTouchDown(float x, float y) {
        if (!fixed_) {
            originX_ = x;
            originY_ = y;
        }
        active_ = true;
    }

    game::GameInput onTouchMove(float x, float y) const {
        if (!active_) return {};
        return joystickInput(originX_, originY_, x, y, radius_, deadzone_);
    }

    void onTouchUp() {
        if (!fixed_) active_ = false;
    }

    bool active() const { return active_; }
    float originX() const { return originX_; }
    float originY() const { return originY_; }

private:
    float radius_ = 120.0f;
    float deadzone_ = 0.15f;
    float originX_ = 0.0f;
    float originY_ = 0.0f;
    bool active_ = false;
    bool fixed_ = false;
};

struct TouchButton {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    bool contains(float px, float py) const {
        return px >= x && px <= x + w && py >= y && py <= y + h;
    }

    bool pressedBy(const std::vector<TouchPoint>& touches) const {
        for (const auto& pt : touches) {
            if (pt.down && contains(pt.x, pt.y)) return true;
        }
        return false;
    }
};

class ButtonLatch {
public:
    bool update(bool pressedNow) {
        const bool rising = pressedNow && !held_;
        held_ = pressedNow;
        return rising;
    }

    bool held() const { return held_; }

private:
    bool held_ = false;
};

struct TouchControls {
    FloatingJoystick move{120.0f, 0.15f};
    TouchButton capture{};

    struct Frame {
        game::GameInput input{};
        bool captureTapped = false;
    };

    Frame resolve(const std::vector<TouchPoint>& touches) {
        Frame out;
        const TouchPoint* stickTouch = nullptr;
        for (const auto& pt : touches) {
            if (pt.down && !capture.contains(pt.x, pt.y)) {
                stickTouch = &pt;
                break;
            }
        }
        if (stickTouch) {
            if (!move.active()) move.onTouchDown(stickTouch->x, stickTouch->y);
            out.input = move.onTouchMove(stickTouch->x, stickTouch->y);
        } else {
            move.onTouchUp();
        }
        out.captureTapped = captureLatch_.update(capture.pressedBy(touches));
        return out;
    }

private:
    ButtonLatch captureLatch_;
};

} // namespace IKore::platform
