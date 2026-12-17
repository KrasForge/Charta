#pragma once

#include "cv/Vectorize.h"
#include "ml/GlyphNet.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <set>
#include <string>
#include <vector>

namespace IKore::game {

inline std::array<const char*, 7> digitFont(int digit) noexcept {
    static constexpr std::array<std::array<const char*, 7>, 10> kGlyphs = {{
        {{".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###."}},
        {{"..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###."}},
        {{".###.", "#...#", "....#", "..##.", ".#...", "#....", "#####"}},
        {{".###.", "#...#", "....#", "..##.", "....#", "#...#", ".###."}},
        {{"...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#."}},
        {{"#####", "#....", "####.", "....#", "....#", "#...#", ".###."}},
        {{".###.", "#....", "####.", "#...#", "#...#", "#...#", ".###."}},
        {{"#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#..."}},
        {{".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###."}},
        {{".###.", "#...#", "#...#", ".####", "....#", "...#.", ".###."}},
    }};
    return kGlyphs[static_cast<std::size_t>(std::clamp(digit, 0, 9))];
}

inline cv::Mask renderDigit(int digit, int scale = 3, int pad = 2) {
    const auto rows = digitFont(digit);
    const int s = std::max(1, scale);
    const int p = std::max(0, pad);
    cv::Mask out(5 * s + 2 * p, 7 * s + 2 * p);
    for (int r = 0; r < 7; ++r) {
        for (int c = 0; c < 5; ++c) {
            if (rows[static_cast<std::size_t>(r)][static_cast<std::size_t>(c)] != '#') continue;
            for (int dy = 0; dy < s; ++dy) {
                for (int dx = 0; dx < s; ++dx) out.set(p + c * s + dx, p + r * s + dy, 1);
            }
        }
    }
    return out;
}

inline ml::GlyphClassifier trainDigitClassifier(int size = 12) {
    std::vector<std::vector<float>> feats;
    std::vector<int> targets;
    std::vector<std::string> names;
    feats.reserve(30);
    targets.reserve(30);
    names.reserve(10);
    for (int d = 0; d <= 9; ++d) {
        names.push_back(std::to_string(d));
        for (int s : {2, 3, 4}) {
            feats.push_back(ml::normalizeGlyph(renderDigit(d, s), size));
            targets.push_back(d);
        }
    }
    ml::GlyphClassifier model;
    model.train(feats, targets, names, 400, 0.5f, 1);
    return model;
}

inline int recognizeDigit(const ml::GlyphClassifier& clf, const cv::Mask& mask, int size = 12,
                          float minConfidence = 0.6f) {
    const auto pred = clf.classifyGlyph(mask, size, minConfidence);
    if (pred.lowConfidence || pred.label.empty()) return -1;
    const char ch = pred.label.front();
    return (ch >= '0' && ch <= '9') ? (ch - '0') : -1;
}

struct LinkableSymbol {
    std::string type;
    float x = 0.0f;
    float z = 0.0f;
};

struct DigitMark {
    cv::Mask mask;
    float x = 0.0f;
    float z = 0.0f;
};

inline std::vector<std::string> linkDigitIds(const std::vector<LinkableSymbol>& symbols,
                                             const std::vector<DigitMark>& marks,
                                             const ml::GlyphClassifier& clf, int size = 12,
                                             float minConfidence = 0.6f) {
    std::vector<int> assigned(symbols.size(), -1);
    if (!symbols.empty()) {
        for (const auto& mark : marks) {
            const int digit = recognizeDigit(clf, mark.mask, size, minConfidence);
            if (digit < 0) continue;
            std::size_t nearest = 0;
            float bestD2 = std::numeric_limits<float>::max();
            for (std::size_t i = 0; i < symbols.size(); ++i) {
                const float dx = symbols[i].x - mark.x;
                const float dz = symbols[i].z - mark.z;
                const float d2 = dx * dx + dz * dz;
                if (d2 < bestD2) {
                    bestD2 = d2;
                    nearest = i;
                }
            }
            if (assigned[nearest] < 0) assigned[nearest] = digit;
        }
    }

    std::set<int> taken;
    for (int id : assigned) {
        if (id >= 0) taken.insert(id);
    }

    int candidate = 1;
    std::vector<std::string> tagged;
    tagged.reserve(symbols.size());
    for (std::size_t i = 0; i < symbols.size(); ++i) {
        if (assigned[i] < 0) {
            while (taken.count(candidate) != 0) ++candidate;
            assigned[i] = candidate;
            taken.insert(candidate);
        }
        tagged.push_back(symbols[i].type + "@" + std::to_string(assigned[i]));
    }
    return tagged;
}

} // namespace IKore::game
