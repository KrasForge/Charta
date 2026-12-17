#pragma once

#include <algorithm>
#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace IKore {

enum class MenuAction { Up, Down, Left, Right, Activate, Back };
enum class MenuItemType { Button, Toggle, Slider, Choice, Label };

struct MenuItem {
    std::string label;
    MenuItemType type = MenuItemType::Button;
    bool enabled = true;

    std::function<void()> onActivate;

    std::function<bool()> getBool;
    std::function<void(bool)> setBool;

    std::function<float()> getFloat;
    std::function<void(float)> setFloat;
    float minValue = 0.0f;
    float maxValue = 1.0f;
    float step = 0.1f;

    std::function<int()> getChoice;
    std::function<void(int)> setChoice;
    std::vector<std::string> options;

    bool selectable() const noexcept { return enabled && type != MenuItemType::Label; }
};

inline MenuItem menuLabel(std::string text) {
    MenuItem row;
    row.label = std::move(text);
    row.type = MenuItemType::Label;
    return row;
}

inline MenuItem menuButton(std::string label, std::function<void()> onActivate) {
    MenuItem row;
    row.label = std::move(label);
    row.type = MenuItemType::Button;
    row.onActivate = std::move(onActivate);
    return row;
}

inline MenuItem menuToggle(std::string label, std::function<bool()> getter, std::function<void(bool)> setter) {
    MenuItem row;
    row.label = std::move(label);
    row.type = MenuItemType::Toggle;
    row.getBool = std::move(getter);
    row.setBool = std::move(setter);
    return row;
}

inline MenuItem menuSlider(std::string label, std::function<float()> getter, std::function<void(float)> setter,
                           float minValue, float maxValue, float step) {
    MenuItem row;
    row.label = std::move(label);
    row.type = MenuItemType::Slider;
    row.getFloat = std::move(getter);
    row.setFloat = std::move(setter);
    row.minValue = minValue;
    row.maxValue = maxValue;
    row.step = step;
    return row;
}

inline MenuItem menuChoice(std::string label, std::vector<std::string> options,
                           std::function<int()> getter, std::function<void(int)> setter) {
    MenuItem row;
    row.label = std::move(label);
    row.type = MenuItemType::Choice;
    row.options = std::move(options);
    row.getChoice = std::move(getter);
    row.setChoice = std::move(setter);
    return row;
}

class Menu {
public:
    explicit Menu(std::string title = {}) : heading_(std::move(title)) {}

    const std::string& title() const noexcept { return heading_; }
    void setTitle(std::string title) { heading_ = std::move(title); }

    void add(MenuItem item) {
        rows_.push_back(std::move(item));
        if (focusIdx_ < 0 && rows_.back().selectable()) {
            focusIdx_ = static_cast<int>(rows_.size()) - 1;
        }
    }

    const std::vector<MenuItem>& items() const noexcept { return rows_; }
    std::size_t count() const noexcept { return rows_.size(); }
    int focus() const noexcept { return focusIdx_; }
    bool hasFocus() const noexcept { return focusIdx_ >= 0 && focusIdx_ < static_cast<int>(rows_.size()); }

    void setFocus(int index) noexcept {
        if (index >= 0 && index < static_cast<int>(rows_.size()) &&
            rows_[static_cast<std::size_t>(index)].selectable()) {
            focusIdx_ = index;
        }
    }

    void focusNext() noexcept { stepFocus(+1); }
    void focusPrev() noexcept { stepFocus(-1); }

    bool activate() {
        if (!hasFocus()) return false;
        const auto& row = rows_[static_cast<std::size_t>(focusIdx_)];
        if (row.type == MenuItemType::Button) {
            if (!row.onActivate) return false;
            row.onActivate();
            return true;
        }
        if (row.type == MenuItemType::Toggle) {
            if (!row.getBool || !row.setBool) return false;
            row.setBool(!row.getBool());
            return true;
        }
        if (row.type == MenuItemType::Choice) return shiftChoice(row, +1, true);
        return false;
    }

    bool adjustRight() { return nudge(+1); }
    bool adjustLeft() { return nudge(-1); }

private:
    void stepFocus(int delta) noexcept {
        const int n = static_cast<int>(rows_.size());
        if (n <= 0 || focusIdx_ < 0) return;
        int cur = focusIdx_;
        for (int tries = 0; tries < n; ++tries) {
            cur = (cur + delta + n) % n;
            if (rows_[static_cast<std::size_t>(cur)].selectable()) {
                focusIdx_ = cur;
                return;
            }
        }
    }

    bool nudge(int delta) {
        if (!hasFocus()) return false;
        const auto& row = rows_[static_cast<std::size_t>(focusIdx_)];
        if (row.type == MenuItemType::Slider) {
            if (!row.getFloat || !row.setFloat) return false;
            const float next = std::clamp(row.getFloat() + static_cast<float>(delta) * row.step,
                                          row.minValue, row.maxValue);
            row.setFloat(next);
            return true;
        }
        if (row.type == MenuItemType::Choice) return shiftChoice(row, delta, false);
        if (row.type == MenuItemType::Toggle) {
            if (!row.setBool) return false;
            row.setBool(delta > 0);
            return true;
        }
        return false;
    }

    static bool shiftChoice(const MenuItem& row, int delta, bool wrap) {
        if (!row.getChoice || !row.setChoice || row.options.empty()) return false;
        const int total = static_cast<int>(row.options.size());
        int idx = row.getChoice() + delta;
        idx = wrap ? ((idx % total + total) % total) : std::clamp(idx, 0, total - 1);
        row.setChoice(idx);
        return true;
    }

    std::string heading_;
    std::vector<MenuItem> rows_;
    int focusIdx_ = -1;
};

class MenuStack {
public:
    void open(Menu* menu) {
        if (menu) frames_.push_back(menu);
    }

    void back() {
        if (!frames_.empty()) frames_.pop_back();
    }

    void closeAll() { frames_.clear(); }
    bool isOpen() const noexcept { return !frames_.empty(); }
    std::size_t depth() const noexcept { return frames_.size(); }
    Menu* current() const noexcept { return frames_.empty() ? nullptr : frames_.back(); }

    void handle(MenuAction action) {
        Menu* active = current();
        if (!active) return;
        switch (action) {
            case MenuAction::Up: active->focusPrev(); break;
            case MenuAction::Down: active->focusNext(); break;
            case MenuAction::Left: active->adjustLeft(); break;
            case MenuAction::Right: active->adjustRight(); break;
            case MenuAction::Activate: active->activate(); break;
            case MenuAction::Back: back(); break;
        }
    }

private:
    std::vector<Menu*> frames_;
};

} // namespace IKore
