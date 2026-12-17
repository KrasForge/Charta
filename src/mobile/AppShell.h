#pragma once

#include "doodle/Doodle.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace IKore::mobile {

enum class TouchPhase { Down, Move, Up };

struct TouchEvent {
    int pointerId = 0;
    TouchPhase phase = TouchPhase::Down;
    float x = 0.0f;
    float y = 0.0f;
};

struct Stroke {
    std::vector<cv::Point> points;
    int r = 20;
    int g = 20;
    int b = 20;
    int thickness = 2; // square brush half-extent in pixels
};

class DrawCanvas {
public:
    int width = 256;
    int height = 256;
    std::vector<Stroke> strokes;

    DrawCanvas() = default;
    DrawCanvas(int w, int h) : width(w), height(h) {}

    void setPen(int red, int green, int blue, int thick = 2) {
        penR_ = red;
        penG_ = green;
        penB_ = blue;
        penThickness_ = thick;
    }

    void onTouch(const TouchEvent& ev) {
        if (ev.phase == TouchPhase::Down) {
            Stroke next;
            next.r = penR_;
            next.g = penG_;
            next.b = penB_;
            next.thickness = penThickness_;
            next.points.push_back({ev.x, ev.y});
            strokes.push_back(std::move(next));
            drawing_ = true;
            return;
        }
        if (drawing_ && !strokes.empty()) {
            strokes.back().points.push_back({ev.x, ev.y});
        }
        if (ev.phase == TouchPhase::Up) {
            drawing_ = false;
        }
    }

    void addStroke(const Stroke& stroke) { strokes.push_back(stroke); }

    void clear() {
        strokes.clear();
        drawing_ = false;
    }

    cv::Image rasterize() const {
        cv::Image canvasImg(width, height, 3);
        std::fill(canvasImg.data.begin(), canvasImg.data.end(), static_cast<std::uint8_t>(250));

        for (const Stroke& stroke : strokes) {
            const std::size_t n = stroke.points.size();
            if (n == 0) continue;
            if (n == 1) {
                const int px = static_cast<int>(stroke.points[0].x);
                const int py = static_cast<int>(stroke.points[0].y);
                rasterSegment(canvasImg, px, py, px, py, stroke);
                continue;
            }
            for (std::size_t i = 0; i + 1 < n; ++i) {
                rasterSegment(
                    canvasImg,
                    static_cast<int>(stroke.points[i].x),
                    static_cast<int>(stroke.points[i].y),
                    static_cast<int>(stroke.points[i + 1].x),
                    static_cast<int>(stroke.points[i + 1].y),
                    stroke);
            }
        }
        return canvasImg;
    }

private:
    static void paintBrush(cv::Image& img, int cx, int cy, int halfSize,
                           std::uint8_t r, std::uint8_t g, std::uint8_t b) {
        if (halfSize < 0) return;
        const int x0 = std::max(0, cx - halfSize);
        const int x1 = std::min(img.width - 1, cx + halfSize);
        const int y0 = std::max(0, cy - halfSize);
        const int y1 = std::min(img.height - 1, cy + halfSize);
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                img.set(x, y, 0, r);
                img.set(x, y, 1, g);
                img.set(x, y, 2, b);
            }
        }
    }

    static void rasterSegment(cv::Image& img, int x0, int y0, int x1, int y1, const Stroke& s) {
        const auto r = static_cast<std::uint8_t>(s.r);
        const auto g = static_cast<std::uint8_t>(s.g);
        const auto b = static_cast<std::uint8_t>(s.b);
        const int adx = std::abs(x1 - x0);
        const int ady = std::abs(y1 - y0);
        const int stepX = x0 < x1 ? 1 : -1;
        const int stepY = y0 < y1 ? 1 : -1;
        const bool xMajor = adx >= ady;
        const int majorSpan = xMajor ? adx : ady;
        const int minorSpan = xMajor ? ady : adx;

        int x = x0;
        int y = y0;
        int decision = 2 * minorSpan - majorSpan;
        for (int i = 0; i <= majorSpan; ++i) {
            paintBrush(img, x, y, s.thickness, r, g, b);
            if (i == majorSpan) break;
            const bool advanceMinor = decision >= 0;
            if (advanceMinor) decision -= 2 * majorSpan;
            decision += 2 * minorSpan;
            if (xMajor) {
                x += stepX;
                if (advanceMinor) y += stepY;
            } else {
                y += stepY;
                if (advanceMinor) x += stepX;
            }
        }
    }

    bool drawing_ = false;
    int penR_ = 20;
    int penG_ = 20;
    int penB_ = 20;
    int penThickness_ = 2;
};

enum class AppState { Draw, Review, Play, Share };

class AppShell {
public:
    AppShell() = default;
    explicit AppShell(int canvasW, int canvasH) : canvas_(canvasW, canvasH) {}

    AppState state() const { return state_; }
    DrawCanvas& canvas() { return canvas_; }
    doodle::InterpretedLevel& level() { return level_; }
    const doodle::DungeonGame& game() const { return game_; }
    const std::string& sharePayload() const { return shareJson_; }
    doodle::Options& options() { return options_; }

    void onDrawTouch(const TouchEvent& ev) {
        if (state_ == AppState::Draw) canvas_.onTouch(ev);
    }

    void snap() {
        doodle::Options cfg = options_;
        cfg.rectifyFirst = false; // canvas rasterization is already top-down
        level_ = doodle::interpretPhoto(canvas_.rasterize(), cfg);
        state_ = AppState::Review;
    }

    bool startPlay() {
        if (state_ != AppState::Review || !level_.readyToPlay()) return false;
        game_ = doodle::loadGame(doodle::buildScene(level_));
        state_ = AppState::Play;
        return true;
    }

    void setMoveInput(float dx, float dz) {
        moveX_ = dx;
        moveZ_ = dz;
    }

    void update(float dt) {
        if (state_ != AppState::Play) return;
        game_.update(game::GameInput{moveX_, moveZ_}, dt);
    }

    bool gameFinished() const { return game_.won() || game_.lost(); }

    void share() {
        shareJson_ = doodle::saveLevel(level_.toLevelSpec());
        state_ = AppState::Share;
    }

    void newDrawing() {
        canvas_.clear();
        level_ = doodle::InterpretedLevel{};
        shareJson_.clear();
        moveX_ = 0.0f;
        moveZ_ = 0.0f;
        state_ = AppState::Draw;
    }

private:
    AppState state_ = AppState::Draw;
    DrawCanvas canvas_;
    doodle::Options options_;
    doodle::InterpretedLevel level_;
    doodle::DungeonGame game_;
    std::string shareJson_;
    float moveX_ = 0.0f;
    float moveZ_ = 0.0f;
};

} // namespace IKore::mobile
