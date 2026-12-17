#pragma once

#include "cv/Image.h"
#include "cv/Rectify.h"
#include "cv/Vectorize.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace IKore::cv {

inline Image flattenIllumination(const Image& img, int radius = 15) {
    Image out(img.width, img.height, 1);
    if (img.width <= 0 || img.height <= 0) return out;
    const charta_internal::LumIntegral integral(img);
    for (int y = 0; y < img.height; ++y) {
        for (int x = 0; x < img.width; ++x) {
            const float localBg = integral.boxMean(x, y, radius);
            const float norm = localBg > 1.0f ? img.luminance(x, y) / localBg : 1.0f;
            out.set(x, y, 0, clampByte(norm * 255.0f));
        }
    }
    return out;
}

namespace detail {

inline double skewEnergy(const Mask& m, float theta) {
    const int bins = m.width + m.height + 2;
    std::vector<int> rowHist(static_cast<std::size_t>(bins), 0);
    std::vector<int> colHist(static_cast<std::size_t>(bins), 0);
    const float cs = std::cos(theta);
    const float sn = std::sin(theta);

    for (int y = 0; y < m.height; ++y) {
        for (int x = 0; x < m.width; ++x) {
            if (!m.get(x, y)) continue;
            const int r = static_cast<int>(std::lround(y * cs - x * sn)) + m.width;
            const int c = static_cast<int>(std::lround(x * cs + y * sn));
            if (r >= 0 && r < bins) ++rowHist[r];
            if (c >= 0 && c < bins) ++colHist[c];
        }
    }
    double total = 0.0;
    for (int i = 0; i < bins; ++i) {
        total += static_cast<double>(rowHist[i]) * rowHist[i] +
                 static_cast<double>(colHist[i]) * colHist[i];
    }
    return total;
}

inline Mask dilateBox(const Mask& m, int rad) {
    if (rad <= 0) return m;
    Mask out(m.width, m.height);
    for (int y = 0; y < m.height; ++y) {
        for (int x = 0; x < m.width; ++x) {
            for (int dy = -rad; dy <= rad; ++dy) {
                bool hit = false;
                for (int dx = -rad; dx <= rad; ++dx) {
                    if (m.get(x + dx, y + dy)) {
                        out.set(x, y, 1);
                        hit = true;
                        break;
                    }
                }
                if (hit) break;
            }
        }
    }
    return out;
}

inline Mask strokeValleys(const Image& img, int probe = 4, float minContrast = 18.0f) {
    Mask out(img.width, img.height);
    if (img.width <= 0 || img.height <= 0) return out;
    const auto clampedLum = [&](int x, int y) noexcept {
        return img.luminance(std::clamp(x, 0, img.width - 1), std::clamp(y, 0, img.height - 1));
    };
    for (int y = 0; y < img.height; ++y) {
        for (int x = 0; x < img.width; ++x) {
            const float center = clampedLum(x, y);
            const bool horiz = clampedLum(x - probe, y) - center > minContrast &&
                               clampedLum(x + probe, y) - center > minContrast;
            const bool vert = clampedLum(x, y - probe) - center > minContrast &&
                              clampedLum(x, y + probe) - center > minContrast;
            if (horiz || vert) out.set(x, y, 1);
        }
    }
    return out;
}

} // namespace detail

inline float estimateSkewAngle(const Mask& m, float maxDeg = 12.0f, float stepDeg = 0.5f) {
    if (m.count() == 0 || maxDeg <= 0.0f || stepDeg <= 0.0f) return 0.0f;
    constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
    float bestAngle = 0.0f;
    double bestScore = -1.0;
    for (float deg = -maxDeg; deg <= maxDeg + 1e-4f; deg += stepDeg) {
        if (const double score = detail::skewEnergy(m, deg * kDegToRad); score > bestScore) {
            bestScore = score;
            bestAngle = deg;
        }
    }
    return -bestAngle;
}

inline Image deskewImage(const Image& img, float angleDeg) {
    if (std::fabs(angleDeg) < 1e-3f || img.width <= 0 || img.height <= 0) return img;
    constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
    const float rad = angleDeg * kDegToRad;
    const float cs = std::cos(rad);
    const float sn = std::sin(rad);
    const float cx = (img.width - 1) * 0.5f;
    const float cy = (img.height - 1) * 0.5f;
    Mat3 map{{cs, sn, cx - cs * cx - sn * cy, -sn, cs, cy + sn * cx - cs * cy, 0.0, 0.0, 1.0}};
    return warpPerspective(img, map, img.width, img.height);
}

inline std::vector<float> estimateBackgroundColor(const Image& img, int border = 2) {
    std::vector<float> mean(static_cast<std::size_t>(std::max(1, img.channels)), 0.0f);
    if (img.width <= 0 || img.height <= 0 || img.channels <= 0) return mean;
    border = std::max(1, border);
    long n = 0;
    for (int y = 0; y < img.height; ++y) {
        for (int x = 0; x < img.width; ++x) {
            if (x >= border && y >= border && x < img.width - border && y < img.height - border) continue;
            for (int c = 0; c < img.channels; ++c) mean[c] += img.at(x, y, c);
            ++n;
        }
    }
    if (n > 0) {
        for (float& v : mean) v /= static_cast<float>(n);
    }
    return mean;
}

struct BackgroundField {
    std::vector<float> tl;
    std::vector<float> tr;
    std::vector<float> bl;
    std::vector<float> br;
    int channels = 0;
};

inline BackgroundField estimateBackgroundField(const Image& img, int border = 2) {
    BackgroundField field;
    field.channels = std::max(1, img.channels);
    field.tl.assign(static_cast<std::size_t>(field.channels), 0.0f);
    field.tr = field.bl = field.br = field.tl;
    if (img.width <= 0 || img.height <= 0 || img.channels <= 0) return field;
    border = std::max(1, border);

    const auto nc = static_cast<std::size_t>(img.channels);
    std::vector<float> quadSum[4];
    for (auto& v : quadSum) v.assign(nc, 0.0f);
    long quadCount[4] = {0, 0, 0, 0};
    std::vector<float> totalSum(nc, 0.0f);
    long totalCount = 0;

    const int midX = img.width / 2;
    const int midY = img.height / 2;
    for (int y = 0; y < img.height; ++y) {
        for (int x = 0; x < img.width; ++x) {
            if (x >= border && y >= border && x < img.width - border && y < img.height - border) continue;
            const int q = (x >= midX ? 1 : 0) + (y >= midY ? 2 : 0);
            for (std::size_t c = 0; c < nc; ++c) {
                const auto v = static_cast<float>(img.at(x, y, static_cast<int>(c)));
                quadSum[q][c] += v;
                totalSum[c] += v;
            }
            ++quadCount[q];
            ++totalCount;
        }
    }
    if (totalCount > 0) {
        for (float& v : totalSum) v /= static_cast<float>(totalCount);
    }
    std::vector<float>* targets[4] = {&field.tl, &field.tr, &field.bl, &field.br};
    for (int q = 0; q < 4; ++q) {
        if (quadCount[q] > 0) {
            for (std::size_t c = 0; c < nc; ++c) {
                (*targets[q])[c] = quadSum[q][c] / static_cast<float>(quadCount[q]);
            }
        } else {
            *targets[q] = totalSum;
        }
    }
    return field;
}

inline float backgroundColorAt(const BackgroundField& f, int x, int y, int w, int h, int c) noexcept {
    const float u = w > 1 ? static_cast<float>(x) / static_cast<float>(w - 1) : 0.0f;
    const float v = h > 1 ? static_cast<float>(y) / static_cast<float>(h - 1) : 0.0f;
    const float top = f.tl[c] * (1.0f - u) + f.tr[c] * u;
    const float bot = f.bl[c] * (1.0f - u) + f.br[c] * u;
    return top * (1.0f - v) + bot * v;
}

inline Mask foregroundMask(const Image& img, float threshold = 60.0f, int border = 2) {
    Mask out(img.width, img.height);
    if (img.width <= 0 || img.height <= 0 || img.channels <= 0) return out;
    const BackgroundField bg = estimateBackgroundField(img, border);
    for (int y = 0; y < img.height; ++y) {
        for (int x = 0; x < img.width; ++x) {
            float l1 = 0.0f;
            for (int c = 0; c < img.channels; ++c) {
                l1 += std::fabs(static_cast<float>(img.at(x, y, c)) -
                                backgroundColorAt(bg, x, y, img.width, img.height, c));
            }
            if (l1 > threshold) out.set(x, y, 1);
        }
    }
    return out;
}

inline void keepLargestComponent(Mask& m) {
    std::vector<std::pair<int, int>> largest;
    detail::forEachComponent8(
        m.width, m.height, [&](int x, int y) { return m.get(x, y) != 0; },
        [&](const std::vector<std::pair<int, int>>& comp) {
            if (comp.size() > largest.size()) largest = comp;
        });
    std::fill(m.px.begin(), m.px.end(), 0);
    for (const auto& [x, y] : largest) m.set(x, y, 1);
}

inline Quad detectPaperQuadRobust(const Image& img, float threshold = 60.0f) {
    if (img.width <= 1 || img.height <= 1) return detail::fullFrameQuad(img.width, img.height);
    Mask fg = foregroundMask(img, threshold);
    keepLargestComponent(fg);
    if (fg.count() < (img.width * img.height) / 100) return detail::fullFrameQuad(img.width, img.height);
    return detail::quadFromPixels(img.width, img.height,
                                  [&](int x, int y) { return fg.get(x, y) != 0; });
}

inline Image rectifyRobust(const Image& photo, int outSize, float threshold = 60.0f) {
    return detail::rectifyFromQuad(photo, detectPaperQuadRobust(photo, threshold), outSize);
}

inline Polyline mergeCollinear(const Polyline& poly, float angleTolDeg = 12.0f) {
    if (poly.size() < 3) return poly;
    constexpr float kRadToDeg = 180.0f / 3.14159265358979323846f;
    Polyline out;
    out.reserve(poly.size());
    out.push_back(poly.front());
    for (std::size_t i = 1; i + 1 < poly.size(); ++i) {
        const Point& a = out.back();
        const Point& b = poly[i];
        const Point& c = poly[i + 1];
        const float ux = b.x - a.x, uy = b.y - a.y;
        const float vx = c.x - b.x, vy = c.y - b.y;
        if (ux * ux + uy * uy < 1e-12f || vx * vx + vy * vy < 1e-12f) continue;
        const float turnDeg = std::atan2(std::fabs(ux * vy - uy * vx), ux * vx + uy * vy) * kRadToDeg;
        if (turnDeg >= angleTolDeg) out.push_back(b);
    }
    out.push_back(poly.back());
    return out;
}

struct RobustOptions {
    int illumRadius = 15;
    bool deskew = true;
    float maxSkewDeg = 12.0f;
    float collinearTolDeg = 18.0f;
    float closeLoopFactor = 1.5f;
    bool suppressShadowEdges = true;
    int shadowProbe = 4;
    float shadowMinContrast = 18.0f;
    VectorizeOptions vec{};
};

inline std::vector<Polyline> vectorizeWallsRobust(const Image& img, const RobustOptions& opt = {}) {
    Image flat = flattenIllumination(img, opt.illumRadius);
    Image alignedOrig = img;
    if (opt.deskew) {
        Mask seed = binarizeAdaptive(flat, opt.vec.adaptiveRadius, opt.vec.threshC);
        denoise(seed, opt.vec.minComponentArea);
        const float angle = estimateSkewAngle(seed, opt.maxSkewDeg);
        if (std::fabs(angle) > 0.25f) {
            flat = deskewImage(flat, angle);
            alignedOrig = deskewImage(alignedOrig, angle);
        }
    }

    Mask ink = binarizeAdaptive(flat, opt.vec.adaptiveRadius, opt.vec.threshC);
    denoise(ink, opt.vec.minComponentArea);

    if (opt.suppressShadowEdges) {
        const Mask valleys = detail::dilateBox(
            detail::strokeValleys(alignedOrig, opt.shadowProbe, opt.shadowMinContrast), 1);
        for (std::size_t i = 0; i < ink.px.size(); ++i) {
            if (!valleys.px[i]) ink.px[i] = 0;
        }
        denoise(ink, opt.vec.minComponentArea);
    }

    const auto rawPaths = tracePolylines(thinZhangSuen(ink));
    std::vector<Polyline> out;
    for (const auto& p : rawPaths) {
        if (p.size() < 2) continue;
        auto simplified = mergeCollinear(douglasPeucker(p, opt.vec.simplifyEps), opt.collinearTolDeg);
        auto clean = mergeCollinear(snapPolyline(simplified, opt.vec.gridSize), opt.collinearTolDeg);
        if (clean.size() < 2) continue;
        const float dx = clean.front().x - clean.back().x;
        const float dy = clean.front().y - clean.back().y;
        const float gap = std::sqrt(dx * dx + dy * dy);
        if (gap > 1e-3f && gap <= opt.closeLoopFactor * opt.vec.gridSize) clean.push_back(clean.front());
        out.push_back(std::move(clean));
    }
    return out;
}

} // namespace IKore::cv
