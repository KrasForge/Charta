#pragma once

#include "core/Settings.h"
#include "game/DungeonRenderData.h"
#include "game/GameEvents.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace IKore::game {

enum class SoundCue { None, Coin, Key, Door, Switch, Hazard, Win, Lose, MenuMove, MenuSelect };

inline SoundCue cueForEvent(GameEventType type) {
    switch (type) {
        case GameEventType::CoinPickup: return SoundCue::Coin;
        case GameEventType::KeyPickup: return SoundCue::Key;
        case GameEventType::DoorOpen: return SoundCue::Door;
        case GameEventType::SwitchToggle: return SoundCue::Switch;
        case GameEventType::Win: return SoundCue::Win;
        case GameEventType::Lose: return SoundCue::Lose;
    }
    return SoundCue::None;
}

inline const char* soundCueName(SoundCue cue) {
    static constexpr const char* kNames[10] = {
        "none", "coin", "key", "door", "switch", "hazard", "win", "lose", "menu_move", "menu_select",
    };
    const int idx = static_cast<int>(cue);
    return (idx >= 0 && idx < 10) ? kNames[idx] : "none";
}

enum class AudioChannel { Master, Music, Sfx };

struct AudioMix {
    float master = 1.0f;
    float music = 0.8f;
    float sfx = 1.0f;
    bool muted = false;

    static float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

    float channel(AudioChannel ch) const {
        if (ch == AudioChannel::Master) return master;
        if (ch == AudioChannel::Music) return music;
        if (ch == AudioChannel::Sfx) return sfx;
        return 1.0f;
    }

    float effectiveGain(AudioChannel ch) const {
        if (muted) return 0.0f;
        const float sub = ch == AudioChannel::Master ? 1.0f : clamp01(channel(ch));
        return clamp01(master) * sub;
    }

    void save(Settings& s, const std::string& prefix = "audio.") const {
        s.setFloat(prefix + "master", master);
        s.setFloat(prefix + "music", music);
        s.setFloat(prefix + "sfx", sfx);
        s.setBool(prefix + "muted", muted);
    }

    void load(const Settings& s, const std::string& prefix = "audio.") {
        master = s.getFloat(prefix + "master", master);
        music = s.getFloat(prefix + "music", music);
        sfx = s.getFloat(prefix + "sfx", sfx);
        muted = s.getBool(prefix + "muted", muted);
    }
};

struct AccessibilityOptions {
    bool reducedMotion = false;
    bool cueSubtitles = false;

    void save(Settings& s, const std::string& prefix = "a11y.") const {
        s.setBool(prefix + "reduced_motion", reducedMotion);
        s.setBool(prefix + "cue_subtitles", cueSubtitles);
    }

    void load(const Settings& s, const std::string& prefix = "a11y.") {
        reducedMotion = s.getBool(prefix + "reduced_motion", reducedMotion);
        cueSubtitles = s.getBool(prefix + "cue_subtitles", cueSubtitles);
    }
};

enum class ColorVisionMode { Default, Deuteranopia, Protanopia, Tritanopia };

inline const std::vector<std::string>& paletteTypes() {
    static const std::vector<std::string> kTypes = {
        "wall", "player", "enemy", "coin", "exit", "key", "switch", "hazard",
    };
    return kTypes;
}

inline float luminance(const RenderColor& c) {
    return 0.299f * c.r + 0.587f * c.g + 0.114f * c.b;
}

// Default uses RGB distance; deficiencies weight preserved luminance (2x) plus surviving chroma axis.
inline float colorContrast(const RenderColor& a, const RenderColor& b, ColorVisionMode mode) {
    if (mode == ColorVisionMode::Default) {
        const float dr = a.r - b.r;
        const float dg = a.g - b.g;
        const float db = a.b - b.b;
        return std::sqrt(dr * dr + dg * dg + db * db);
    }
    const float dl = 2.0f * (luminance(a) - luminance(b));
    const float dc = mode == ColorVisionMode::Tritanopia
                         ? (a.r - a.g) - (b.r - b.g)
                         : (a.b - 0.5f * (a.r + a.g)) - (b.b - 0.5f * (b.r + b.g));
    return std::sqrt(dl * dl + dc * dc);
}

struct AccessibilityPalette {
    ColorVisionMode mode = ColorVisionMode::Default;
    std::map<std::string, RenderColor> overrides;

    RenderColor colorFor(const std::string& type) const {
        const auto it = overrides.find(type);
        return it == overrides.end() ? renderColorForType(type) : it->second;
    }

    float minPairwiseContrast() const {
        const auto& kinds = paletteTypes();
        float worst = 1e9f;
        for (std::size_t i = 0; i < kinds.size(); ++i) {
            const RenderColor ci = colorFor(kinds[i]);
            for (std::size_t j = i + 1; j < kinds.size(); ++j) {
                worst = std::min(worst, colorContrast(ci, colorFor(kinds[j]), mode));
            }
        }
        return worst;
    }
};

inline AccessibilityPalette accessibilityPalette(ColorVisionMode mode) {
    return AccessibilityPalette{
        mode,
        {
            {"enemy", {0.45f, 0.05f, 0.05f}},
            {"hazard", {0.70f, 0.25f, 0.05f}},
            {"wall", {0.40f, 0.40f, 0.42f}},
            {"exit", {0.15f, 0.55f, 0.85f}},
            {"switch", {0.20f, 0.75f, 0.70f}},
            {"key", {0.90f, 0.55f, 0.85f}},
            {"player", {0.55f, 0.90f, 0.55f}},
            {"coin", {0.98f, 0.92f, 0.35f}},
        },
    };
}

} // namespace IKore::game
