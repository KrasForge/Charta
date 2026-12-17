#pragma once

#include "game/SpectatorUi.h"
#include "ui/HudFramework.h"

#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

namespace IKore::game {

enum class ScrubCommand { None, TogglePlay, Play, Pause, StepBack, StepForward, SeekFraction };

// Step/seek commands pause playback; SeekFraction maps arg in [0, 1] across [0, length].
inline void applyScrub(ReplayScrubber& scrubber, ScrubCommand cmd, float arg = 0.0f) {
    switch (cmd) {
        case ScrubCommand::TogglePlay:
            scrubber.togglePlay();
            return;
        case ScrubCommand::Play:
            scrubber.play();
            return;
        case ScrubCommand::Pause:
            scrubber.pause();
            return;
        case ScrubCommand::StepBack:
            scrubber.pause();
            if (scrubber.tick() > 0) scrubber.seek(scrubber.tick() - 1);
            return;
        case ScrubCommand::StepForward:
            scrubber.pause();
            if (!scrubber.atEnd()) scrubber.seek(scrubber.tick() + 1);
            return;
        case ScrubCommand::SeekFraction: {
            const float unit = (arg > 0.0f) ? (arg < 1.0f ? arg : 1.0f) : 0.0f;
            const auto target = static_cast<std::size_t>(
                std::floor(unit * static_cast<float>(scrubber.length()) + 0.5f));
            scrubber.pause();
            scrubber.seek(target);
            return;
        }
        case ScrubCommand::None:
            return;
    }
}

inline float scrubProgress(const ReplayScrubber& scrubber) {
    const std::size_t total = scrubber.length();
    if (total == 0) return 0.0f;
    return static_cast<float>(scrubber.tick()) / static_cast<float>(total);
}

inline std::string scrubLabel(const ReplayScrubber& scrubber) {
    const char* mode = scrubber.playing() ? "PLAY " : "PAUSE ";
    return std::string(mode) + std::to_string(scrubber.tick()) + "/" +
           std::to_string(scrubber.length());
}

// Returned Hud captures scrubber by reference and must not outlive it.
inline Hud buildScrubberHud(const ReplayScrubber& scrubber) {
    Hud hud;
    hud.add(hudBar("scrub_bar", HudAnchor::BottomCenter, {0.0f, 24.0f}, {400.0f, 12.0f},
                   [&scrubber] { return scrubProgress(scrubber); }));
    hud.add(hudText("scrub_label", HudAnchor::BottomCenter, {0.0f, 44.0f}, {400.0f, 16.0f},
                    [&scrubber] { return scrubLabel(scrubber); }));
    return hud;
}

// Pixel rect uses top-left origin; bar is in [0, 1].
struct HudDrawItem {
    std::string name;
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
    HudWidget widget = HudWidget::Text;
    float bar = 0.0f;
    std::string text;
    std::vector<std::string> lines;
};

inline std::vector<HudDrawItem> resolveHud(const Hud& hud) {
    const float scale = hud.scale();
    std::vector<HudDrawItem> items;
    items.reserve(hud.count());
    for (const auto& el : hud.elements()) {
        if (!el.visible) continue;
        const HudVec2 origin = hud.positionOf(el);
        items.push_back(HudDrawItem{
            el.name,
            origin.x,
            origin.y,
            el.size.x * scale,
            el.size.y * scale,
            el.widget,
            el.bar(),
            el.text(),
            el.list(),
        });
    }
    return items;
}

} // namespace IKore::game
