#pragma once

#include "render/DebugFont8x8.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace IKore::render {

inline constexpr int kDebugAtlasCols = 16;
inline constexpr int kDebugAtlasRows = 6;
inline constexpr int kDebugGlyphSize = 8;
inline constexpr int kDebugAtlasWidth = kDebugAtlasCols * kDebugGlyphSize;
inline constexpr int kDebugAtlasHeight = kDebugAtlasRows * kDebugGlyphSize;

struct TextVertex {
    float x;
    float y;
    float u;
    float v;
};

inline int debugGlyphIndex(char ch) noexcept {
    const int cp = static_cast<unsigned char>(ch);
    const int offset = cp - kDebugFontFirstChar;
    return (offset >= 0 && offset < kDebugFontGlyphCount) ? offset : ('?' - kDebugFontFirstChar);
}

inline bool debugGlyphPixel(int glyphIndex, int px, int py) noexcept {
    if (glyphIndex < 0 || glyphIndex >= kDebugFontGlyphCount) return false;
    if (px < 0 || px >= kDebugGlyphSize || py < 0 || py >= kDebugGlyphSize) return false;
    return ((kDebugFont8x8[glyphIndex][py] >> px) & 1u) != 0u;
}

inline std::vector<std::uint8_t> buildFontAtlas() {
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(kDebugAtlasWidth) * kDebugAtlasHeight, 0);
    for (int g = 0; g < kDebugFontGlyphCount; ++g) {
        const int ox = (g % kDebugAtlasCols) * kDebugGlyphSize;
        const int oy = (g / kDebugAtlasCols) * kDebugGlyphSize;
        for (int row = 0; row < kDebugGlyphSize; ++row) {
            const unsigned char bits = kDebugFont8x8[g][row];
            const std::size_t dstRow = static_cast<std::size_t>(oy + row) * kDebugAtlasWidth + ox;
            for (int col = 0; col < kDebugGlyphSize; ++col) {
                if ((bits >> col) & 1u) pixels[dstRow + col] = 255;
            }
        }
    }
    return pixels;
}

inline std::uint8_t atlasPixelAt(const std::vector<std::uint8_t>& atlas, float u, float v) noexcept {
    if (atlas.empty()) return 0;
    const float cu = std::clamp(u, 0.0f, 1.0f);
    const float cv = std::clamp(v, 0.0f, 1.0f);
    const int tx = std::min(static_cast<int>(cu * kDebugAtlasWidth), kDebugAtlasWidth - 1);
    const int ty = std::min(static_cast<int>(cv * kDebugAtlasHeight), kDebugAtlasHeight - 1);
    return atlas[static_cast<std::size_t>(ty) * kDebugAtlasWidth + static_cast<std::size_t>(tx)];
}

inline void appendQuad(std::vector<TextVertex>& out, float x0, float y0, float x1, float y1,
                       float u0, float v0, float u1, float v1) {
    const TextVertex tl{x0, y0, u0, v0};
    const TextVertex bl{x0, y1, u0, v1};
    const TextVertex br{x1, y1, u1, v1};
    const TextVertex tr{x1, y0, u1, v0};
    out.insert(out.end(), {tl, bl, br, tl, br, tr});
}

inline std::vector<TextVertex> buildSolidQuad(float x, float y, float width, float height) {
    std::vector<TextVertex> verts;
    verts.reserve(6);
    appendQuad(verts, x, y, x + width, y + height, 0.0f, 0.0f, 0.0f, 0.0f);
    return verts;
}

inline std::size_t buildTextQuads(const std::string& text, float x, float y,
                                  float charW, float charH, std::vector<TextVertex>& out) {
    constexpr float kStepU = static_cast<float>(kDebugGlyphSize) / kDebugAtlasWidth;
    constexpr float kStepV = static_cast<float>(kDebugGlyphSize) / kDebugAtlasHeight;
    std::size_t emitted = 0;
    float cx = x;
    float cy = y;
    for (char ch : text) {
        if (ch == '\n') {
            cx = x;
            cy += charH;
            continue;
        }
        const int g = debugGlyphIndex(ch);
        const float u0 = static_cast<float>((g % kDebugAtlasCols) * kDebugGlyphSize) / kDebugAtlasWidth;
        const float v0 = static_cast<float>((g / kDebugAtlasCols) * kDebugGlyphSize) / kDebugAtlasHeight;
        appendQuad(out, cx, cy, cx + charW, cy + charH, u0, v0, u0 + kStepU, v0 + kStepV);
        cx += charW;
        ++emitted;
    }
    return emitted;
}

} // namespace IKore::render
