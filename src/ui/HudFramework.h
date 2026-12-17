#pragma once

#include <algorithm>
#include <cstddef>
#include <deque>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace IKore {

enum class HudAnchor {
    TopLeft,
    TopCenter,
    TopRight,
    MiddleLeft,
    Center,
    MiddleRight,
    BottomLeft,
    BottomCenter,
    BottomRight
};

enum class HudWidget { Text, Value, Bar, List };

struct HudVec2 {
    float x = 0.0f;
    float y = 0.0f;
};

inline const char* hudAnchorName(HudAnchor anchor) noexcept {
    static constexpr const char* kNames[9] = {
        "TopLeft",    "TopCenter",    "TopRight",
        "MiddleLeft", "Center",       "MiddleRight",
        "BottomLeft", "BottomCenter", "BottomRight",
    };
    const int idx = static_cast<int>(anchor);
    return (idx >= 0 && idx < 9) ? kNames[idx] : "Unknown";
}

inline HudVec2 resolveAnchor(HudAnchor anchor, HudVec2 screen, HudVec2 elementSize, HudVec2 offset) noexcept {
    const int code = static_cast<int>(anchor);
    const int col = code % 3;
    const int row = code / 3;

    const auto alignAxis = [](int slot, float total, float span, float pad) noexcept {
        if (slot == 0) return pad;
        if (slot == 1) return (total - span) * 0.5f + pad;
        return total - span - pad;
    };
    return {alignAxis(col, screen.x, elementSize.x, offset.x),
            alignAxis(row, screen.y, elementSize.y, offset.y)};
}

struct HudElement {
    std::string name;
    HudAnchor anchor = HudAnchor::TopLeft;
    HudVec2 offset{};
    HudVec2 size{};
    HudWidget widget = HudWidget::Text;
    bool visible = true;

    std::function<std::string()> textSource;
    std::function<int()> valueSource;
    std::function<float()> barSource;
    std::function<std::vector<std::string>()> listSource;

    std::string text() const { return textSource ? textSource() : std::string{}; }
    int value() const { return valueSource ? valueSource() : 0; }
    float bar() const { return std::clamp(barSource ? barSource() : 0.0f, 0.0f, 1.0f); }
    std::vector<std::string> list() const { return listSource ? listSource() : std::vector<std::string>{}; }
};

inline HudElement hudText(std::string name, HudAnchor anchor, HudVec2 offset, HudVec2 size,
                          std::function<std::string()> source) {
    HudElement el;
    el.name = std::move(name);
    el.anchor = anchor;
    el.offset = offset;
    el.size = size;
    el.widget = HudWidget::Text;
    el.textSource = std::move(source);
    return el;
}

inline HudElement hudValue(std::string name, HudAnchor anchor, HudVec2 offset, HudVec2 size,
                           std::function<int()> source) {
    HudElement el;
    el.name = std::move(name);
    el.anchor = anchor;
    el.offset = offset;
    el.size = size;
    el.widget = HudWidget::Value;
    el.valueSource = std::move(source);
    return el;
}

inline HudElement hudBar(std::string name, HudAnchor anchor, HudVec2 offset, HudVec2 size,
                         std::function<float()> source) {
    HudElement el;
    el.name = std::move(name);
    el.anchor = anchor;
    el.offset = offset;
    el.size = size;
    el.widget = HudWidget::Bar;
    el.barSource = std::move(source);
    return el;
}

inline HudElement hudList(std::string name, HudAnchor anchor, HudVec2 offset, HudVec2 size,
                          std::function<std::vector<std::string>()> source) {
    HudElement el;
    el.name = std::move(name);
    el.anchor = anchor;
    el.offset = offset;
    el.size = size;
    el.widget = HudWidget::List;
    el.listSource = std::move(source);
    return el;
}

class Hud {
public:
    void setScreenSize(float width, float height) noexcept { viewport_ = {width, height}; }
    HudVec2 screenSize() const noexcept { return viewport_; }

    void setScale(float scale) noexcept {
        if (scale > 0.0f) scale_ = scale;
    }
    float scale() const noexcept { return scale_; }

    HudElement& add(HudElement element) {
        items_.push_back(std::move(element));
        return items_.back();
    }

    void clear() { items_.clear(); }
    std::size_t count() const noexcept { return items_.size(); }
    const std::deque<HudElement>& elements() const noexcept { return items_; }
    std::deque<HudElement>& elements() noexcept { return items_; }

    HudVec2 positionOf(const HudElement& element) const noexcept {
        return resolveAnchor(element.anchor, viewport_, {element.size.x * scale_, element.size.y * scale_},
                             {element.offset.x * scale_, element.offset.y * scale_});
    }

private:
    HudVec2 viewport_{1280.0f, 720.0f};
    float scale_ = 1.0f;
    std::deque<HudElement> items_;
};

} // namespace IKore
