#pragma once

#include "cv/Image.h"
#include "cv/Vectorize.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace IKore::cv {

enum class ColorClass { Green, Red, Yellow, Blue, Unknown };
enum class ShapeClass { Circle, Square, Triangle, Cross, Unknown };

inline const char* colorObject(ColorClass cls) noexcept {
    switch (cls) {
        case ColorClass::Green: return "player";
        case ColorClass::Red: return "enemy";
        case ColorClass::Yellow: return "coin";
        case ColorClass::Blue: return "exit";
        case ColorClass::Unknown: break;
    }
    return "";
}

inline const char* extendedObject(ColorClass cls, ShapeClass shape) noexcept {
    if (cls == ColorClass::Green) {
        if (shape == ShapeClass::Triangle) return "toggle";
        if (shape == ShapeClass::Cross) return "hazard";
        return "player";
    }
    if (cls == ColorClass::Red) {
        if (shape == ShapeClass::Circle) return "enemy_flee";
        if (shape == ShapeClass::Triangle) return "enemy_ranged";
        if (shape == ShapeClass::Cross) return "enemy_patrol";
        return "enemy";
    }
    if (cls == ColorClass::Yellow) {
        return shape == ShapeClass::Triangle ? "key" : "coin";
    }
    if (cls == ColorClass::Blue) {
        if (shape == ShapeClass::Triangle) return "lockeddoor";
        if (shape == ShapeClass::Cross) return "switch";
        return "exit";
    }
    return "";
}

struct ColorScore {
    ColorClass cls = ColorClass::Unknown;
    float confidence = 0.0f;
};

inline ColorScore classifyColor(int rInt, int gInt, int bInt) noexcept {
    const float r = static_cast<float>(rInt);
    const float g = static_cast<float>(gInt);
    const float b = static_cast<float>(bInt);
    const float hi = std::max({r, g, b});
    const float lo = std::min({r, g, b});
    const float span = hi - lo;
    const float sat = hi > 0.0f ? span / hi : 0.0f;
    if (hi < 50.0f || sat < 0.25f) return {};

    float hue = 0.0f;
    if (hi == r) hue = 60.0f * std::fmod((g - b) / span, 6.0f);
    else if (hi == g) hue = 60.0f * ((b - r) / span + 2.0f);
    else hue = 60.0f * ((r - g) / span + 4.0f);
    if (hue < 0.0f) hue += 360.0f;

    static constexpr std::pair<float, ColorClass> kAnchors[4] = {
        {0.0f, ColorClass::Red},
        {60.0f, ColorClass::Yellow},
        {120.0f, ColorClass::Green},
        {240.0f, ColorClass::Blue},
    };
    float bestDelta = 1e9f;
    ColorClass pick = ColorClass::Unknown;
    for (const auto& [refHue, cls] : kAnchors) {
        float d = std::fabs(hue - refHue);
        d = std::min(d, 360.0f - d);
        if (d < bestDelta) {
            bestDelta = d;
            pick = cls;
        }
    }
    const float hueScore = std::max(0.0f, 1.0f - bestDelta / 45.0f);
    const float satScore = std::min(1.0f, (sat - 0.2f) / 0.5f);
    const float score = std::clamp(hueScore * satScore, 0.0f, 1.0f);
    return score > 0.0f ? ColorScore{pick, score} : ColorScore{};
}

struct ShapeScore {
    ShapeClass cls = ShapeClass::Unknown;
    float confidence = 0.0f;
};

inline ShapeScore classifyShape(int bboxW, int bboxH, int area) noexcept {
    if (bboxW <= 0 || bboxH <= 0) return {};
    const float fill = static_cast<float>(area) / static_cast<float>(bboxW * bboxH);
    static constexpr std::pair<float, ShapeClass> kTargets[4] = {
        {1.0f, ShapeClass::Square},
        {0.785f, ShapeClass::Circle},
        {0.5f, ShapeClass::Triangle},
        {0.38f, ShapeClass::Cross},
    };
    float bestDiff = 1e9f;
    ShapeClass pick = ShapeClass::Unknown;
    for (const auto& [target, cls] : kTargets) {
        if (const float diff = std::fabs(fill - target); diff < bestDiff) {
            bestDiff = diff;
            pick = cls;
        }
    }
    return {pick, std::max(0.0f, 1.0f - bestDiff / 0.2f)};
}

struct SymbolResult {
    std::string object;
    ColorClass color = ColorClass::Unknown;
    ShapeClass shape = ShapeClass::Unknown;
    float confidence = 0.0f;
    bool lowConfidence = false;
};

inline SymbolResult recognizeSymbol(int r, int g, int b, int bboxW, int bboxH, int area,
                                    const std::string& defaultObject = "coin",
                                    float minConfidence = 0.35f) {
    const ColorScore col = classifyColor(r, g, b);
    const ShapeScore shp = classifyShape(bboxW, bboxH, area);
    SymbolResult res;
    res.color = col.cls;
    res.shape = shp.cls;
    if (col.cls == ColorClass::Unknown) {
        res.object = defaultObject;
        res.confidence = col.confidence;
        res.lowConfidence = true;
        return res;
    }
    res.confidence = 0.7f * col.confidence + 0.3f * shp.confidence;
    res.lowConfidence = res.confidence < minConfidence;
    res.object = res.lowConfidence ? defaultObject : colorObject(col.cls);
    return res;
}

struct SymbolInstance {
    float cx = 0.0f;
    float cy = 0.0f;
    int minX = 0;
    int minY = 0;
    int maxX = 0;
    int maxY = 0;
    int area = 0;
    SymbolResult result;
};

struct SymbolOptions {
    float minSaturation = 0.25f;
    int minArea = 20;
    std::string defaultObject = "coin";
    float minConfidence = 0.35f;
};

inline std::vector<SymbolInstance> detectSymbols(const Image& img, const SymbolOptions& opt = {}) {
    std::vector<SymbolInstance> found;
    if (img.channels < 3 || img.width <= 0 || img.height <= 0) return found;

    const auto isChromatic = [&](int x, int y) noexcept {
        const float r = img.at(x, y, 0);
        const float g = img.at(x, y, 1);
        const float b = img.at(x, y, 2);
        const float hi = std::max({r, g, b});
        const float lo = std::min({r, g, b});
        return hi >= 50.0f && (hi - lo) / hi >= opt.minSaturation;
    };

    detail::forEachComponent8(img.width, img.height, isChromatic,
                              [&](const std::vector<std::pair<int, int>>& blob) {
                                  const int area = static_cast<int>(blob.size());
                                  if (area < opt.minArea) return;
                                  long sumR = 0, sumG = 0, sumB = 0;
                                  double sumX = 0.0, sumY = 0.0;
                                  int xLo = blob[0].first, xHi = blob[0].first;
                                  int yLo = blob[0].second, yHi = blob[0].second;
                                  for (const auto& [x, y] : blob) {
                                      sumR += img.at(x, y, 0);
                                      sumG += img.at(x, y, 1);
                                      sumB += img.at(x, y, 2);
                                      sumX += x;
                                      sumY += y;
                                      xLo = std::min(xLo, x);
                                      xHi = std::max(xHi, x);
                                      yLo = std::min(yLo, y);
                                      yHi = std::max(yHi, y);
                                  }
                                  SymbolInstance inst;
                                  inst.cx = static_cast<float>(sumX / area);
                                  inst.cy = static_cast<float>(sumY / area);
                                  inst.minX = xLo;
                                  inst.minY = yLo;
                                  inst.maxX = xHi;
                                  inst.maxY = yHi;
                                  inst.area = area;
                                  inst.result = recognizeSymbol(
                                      static_cast<int>(sumR / area), static_cast<int>(sumG / area),
                                      static_cast<int>(sumB / area), xHi - xLo + 1, yHi - yLo + 1, area,
                                      opt.defaultObject, opt.minConfidence);
                                  found.push_back(std::move(inst));
                              });
    return found;
}

} // namespace IKore::cv
