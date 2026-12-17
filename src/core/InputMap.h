#pragma once

#include "core/detail/TextUtil.h"

#include <cstddef>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace IKore {

enum class InputDevice { None, Keyboard, Mouse, Gamepad };

struct InputMapBinding {
    InputDevice device = InputDevice::None;
    int code = -1;

    bool bound() const { return device != InputDevice::None; }
    bool operator==(const InputMapBinding& rhs) const {
        return device == rhs.device && code == rhs.code;
    }
    bool operator!=(const InputMapBinding& rhs) const { return !(*this == rhs); }
};

inline const char* deviceName(InputDevice device) {
    switch (device) {
        case InputDevice::Keyboard: return "keyboard";
        case InputDevice::Mouse: return "mouse";
        case InputDevice::Gamepad: return "gamepad";
        case InputDevice::None: break;
    }
    return "none";
}

inline InputDevice deviceFromName(const std::string& name) {
    if (name == "keyboard") return InputDevice::Keyboard;
    if (name == "mouse") return InputDevice::Mouse;
    if (name == "gamepad") return InputDevice::Gamepad;
    return InputDevice::None;
}

inline std::string toString(const InputMapBinding& binding) {
    return binding.bound() ? (std::string(deviceName(binding.device)) + ":" + std::to_string(binding.code))
                           : "none";
}

inline InputMapBinding bindingFromString(const std::string& text) {
    const std::size_t sep = text.find(':');
    if (sep == std::string::npos) return {};
    const InputDevice dev = deviceFromName(text.substr(0, sep));
    if (dev == InputDevice::None) return {};
    try {
        return {dev, std::stoi(text.substr(sep + 1))};
    } catch (...) {
        return {};
    }
}

class InputMap {
public:
    void addAction(const std::string& name, InputMapBinding defaultBinding = {}) {
        if (lookup_.find(name) != lookup_.end()) return;
        lookup_.emplace(name, rows_.size());
        rows_.push_back({name, defaultBinding, defaultBinding});
    }

    bool hasAction(const std::string& name) const { return lookup_.find(name) != lookup_.end(); }
    std::size_t actionCount() const { return rows_.size(); }
    const std::string& actionName(std::size_t idx) const { return rows_[idx].name; }
    InputMapBinding bindingAt(std::size_t idx) const { return rows_[idx].current; }

    InputMapBinding binding(const std::string& action) const {
        const auto* r = locate(action);
        return r ? r->current : InputMapBinding{};
    }

    void rebind(const std::string& action, InputMapBinding b) {
        if (auto* r = locate(action)) r->current = b;
    }

    void unbind(const std::string& action) { rebind(action, InputMapBinding{}); }

    std::string actionFor(InputMapBinding b) const {
        if (!b.bound()) return {};
        for (const auto& r : rows_) {
            if (r.current == b) return r.name;
        }
        return {};
    }

    std::vector<std::string> conflictsWith(const std::string& action) const {
        std::vector<std::string> shared;
        const auto* target = locate(action);
        if (!target || !target->current.bound()) return shared;
        for (const auto& r : rows_) {
            if (&r != target && r.current == target->current) shared.push_back(r.name);
        }
        return shared;
    }

    bool hasConflict(const std::string& action) const { return !conflictsWith(action).empty(); }

    bool anyConflicts() const {
        for (std::size_t i = 0; i < rows_.size(); ++i) {
            if (!rows_[i].current.bound()) continue;
            for (std::size_t j = i + 1; j < rows_.size(); ++j) {
                if (rows_[j].current == rows_[i].current) return true;
            }
        }
        return false;
    }

    void resetToDefaults() {
        for (auto& r : rows_) r.current = r.fallback;
    }

    std::string serialize() const {
        std::string out;
        for (const auto& r : rows_) out += r.name + "=" + toString(r.current) + "\n";
        return out;
    }

    void load(const std::string& text) {
        charta_internal::parseKeyValueLines(text, [this](const std::string& act, const std::string& val) {
            if (hasAction(act)) rebind(act, bindingFromString(val));
        });
    }

    bool saveToFile(const std::string& path) const { return charta_internal::writeTextFile(path, serialize()); }

    bool loadFromFile(const std::string& path) {
        std::string raw;
        if (!charta_internal::readTextFile(path, raw)) return false;
        load(raw);
        return true;
    }

private:
    struct Row {
        std::string name;
        InputMapBinding current;
        InputMapBinding fallback;
    };

    Row* locate(const std::string& name) {
        const auto it = lookup_.find(name);
        return it == lookup_.end() ? nullptr : &rows_[it->second];
    }

    const Row* locate(const std::string& name) const {
        const auto it = lookup_.find(name);
        return it == lookup_.end() ? nullptr : &rows_[it->second];
    }

    std::vector<Row> rows_;
    std::unordered_map<std::string, std::size_t> lookup_;
};

} // namespace IKore
