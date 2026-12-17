#pragma once

#include "core/InputMap.h"
#include "core/Settings.h"
#include "game/DungeonGame.h"
#include "ui/HudFramework.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

namespace IKore::platform {

// Direction convention: up maps to -Z, right maps to +X.
inline constexpr const char* kMoveUp = "move_up";
inline constexpr const char* kMoveDown = "move_down";
inline constexpr const char* kMoveLeft = "move_left";
inline constexpr const char* kMoveRight = "move_right";

inline void addDefaultMovementActions(InputMap& map) {
    map.addAction(kMoveUp, {InputDevice::Keyboard, 'W'});
    map.addAction(kMoveLeft, {InputDevice::Keyboard, 'A'});
    map.addAction(kMoveDown, {InputDevice::Keyboard, 'S'});
    map.addAction(kMoveRight, {InputDevice::Keyboard, 'D'});
}

struct HeldInputs {
    std::vector<InputMapBinding> held;

    void press(InputMapBinding b) {
        if (!isHeld(b)) held.push_back(b);
    }

    void release(InputMapBinding b) {
        held.erase(std::remove(held.begin(), held.end(), b), held.end());
    }

    void clear() { held.clear(); }

    bool isHeld(const InputMapBinding& b) const {
        return b.bound() && std::find(held.begin(), held.end(), b) != held.end();
    }
};

inline game::GameInput resolveKeyboardMovement(const InputMap& map, const HeldInputs& held) {
    const float dx = static_cast<float>(held.isHeld(map.binding(kMoveRight))) -
                     static_cast<float>(held.isHeld(map.binding(kMoveLeft)));
    const float dz = static_cast<float>(held.isHeld(map.binding(kMoveDown))) -
                     static_cast<float>(held.isHeld(map.binding(kMoveUp)));
    return {dx, dz};
}

struct GamepadState {
    bool connected = false;
    float axisLX = 0.0f;
    float axisLY = 0.0f; // Stick up is -1.
    std::vector<bool> buttons;

    bool button(int code) const {
        return code >= 0 && static_cast<std::size_t>(code) < buttons.size() &&
               buttons[static_cast<std::size_t>(code)];
    }
};

struct GamepadConfig {
    float deadzone = 0.2f;
    bool invertY = false;
};

inline game::GameInput resolveGamepadMovement(const GamepadState& pad, const GamepadConfig& cfg = {}) {
    if (!pad.connected) return {};
    const float x = pad.axisLX;
    const float y = cfg.invertY ? -pad.axisLY : pad.axisLY;
    const float len = std::sqrt(x * x + y * y);
    if (len <= cfg.deadzone || len <= 0.0f || cfg.deadzone >= 1.0f) return {};
    const float gain = ((len - cfg.deadzone) / (1.0f - cfg.deadzone)) / len;
    return {x * gain, y * gain};
}

inline game::GameInput resolveMovement(const InputMap& map, const HeldInputs& held,
                                       const GamepadState& pad, const GamepadConfig& cfg = {}) {
    const game::GameInput stick = resolveGamepadMovement(pad, cfg);
    if (stick.moveX != 0.0f || stick.moveZ != 0.0f) return stick;
    return resolveKeyboardMovement(map, held);
}

class GamepadManager {
public:
    enum class Event { None, Connected, Disconnected };

    Event update(bool connectedNow) {
        if (connectedNow == connected_) return Event::None;
        connected_ = connectedNow;
        return connected_ ? Event::Connected : Event::Disconnected;
    }

    bool connected() const { return connected_; }

private:
    bool connected_ = false;
};

struct SafeAreaInsets {
    float left = 0.0f;
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;
};

struct UiScaleConfig {
    float referenceDpi = 96.0f;
    float minScale = 0.5f;
    float maxScale = 4.0f;
};

struct UiMetrics {
    float scale = 1.0f;
    HudVec2 screen{};
    SafeAreaInsets safe{};

    HudVec2 safeOrigin() const { return {safe.left, safe.top}; }

    HudVec2 safeSize() const {
        return {std::max(0.0f, screen.x - safe.left - safe.right),
                std::max(0.0f, screen.y - safe.top - safe.bottom)};
    }

    float scaled(float dip) const { return dip * scale; }
};

inline UiMetrics computeUiMetrics(float widthPx, float heightPx, float dpi, SafeAreaInsets safe = {},
                                  const UiScaleConfig& cfg = {}) {
    const float baseDpi = cfg.referenceDpi > 0.0f ? cfg.referenceDpi : 96.0f;
    const float ratio = std::max(cfg.minScale, std::min(cfg.maxScale, dpi / baseDpi));
    return {ratio, {widthPx, heightPx}, safe};
}

inline HudVec2 layoutElement(const UiMetrics& m, HudAnchor anchor, HudVec2 sizeDip, HudVec2 offsetDip) {
    const HudVec2 pos = resolveAnchor(anchor, m.safeSize(), {m.scaled(sizeDip.x), m.scaled(sizeDip.y)},
                                      {m.scaled(offsetDip.x), m.scaled(offsetDip.y)});
    return {pos.x + m.safe.left, pos.y + m.safe.top};
}

inline void saveBindings(const InputMap& map, Settings& settings, const std::string& prefix = "input.") {
    for (std::size_t idx = 0; idx < map.actionCount(); ++idx) {
        settings.setString(prefix + map.actionName(idx), toString(map.bindingAt(idx)));
    }
}

inline void loadBindings(InputMap& map, const Settings& settings, const std::string& prefix = "input.") {
    for (std::size_t idx = 0; idx < map.actionCount(); ++idx) {
        const std::string& act = map.actionName(idx);
        const std::string raw = settings.getString(prefix + act, "");
        if (!raw.empty()) map.rebind(act, bindingFromString(raw));
    }
}

} // namespace IKore::platform
