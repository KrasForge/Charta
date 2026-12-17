#pragma once

#include "cv/Image.h"
#include "cv/Rectify.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace IKore::cv {

struct PhotoStressProfile {
    std::string name = "clean_baseline";
    float illumGradient = 0.0f;       // [0..0.85] directional illumination falloff across frame
    float shadowDarkness = 0.0f;      // [0..0.85] soft corner/region shadow attenuation
    float warmCast = 0.0f;            // [0..1.0]  indoor warm tungsten color cast strength
    float perspectiveJitterPx = 0.0f; // >= 0      corner jitter in px (sheet placed over dark desk)
    float sensorNoise = 0.0f;         // >= 0      Gaussian sensor noise std-dev in byte units
    int blurRadius = 0;               // >= 0      box blur radius simulating marker bleed / defocus
    float jpegQuantStep = 0.0f;       // >= 0      8x8 DCT quantization step (0 = disabled)
    std::uint64_t seed = 1;           // deterministic seed for geometry, shadow, and noise
};

enum class FailureStage {
    None,
    Rectify,
    Vectorize,
    Symbols,
    Unsolvable,
};

inline const char* failureStageName(FailureStage stage) noexcept {
    switch (stage) {
        case FailureStage::None: return "None";
        case FailureStage::Rectify: return "Rectify";
        case FailureStage::Vectorize: return "Vectorize";
        case FailureStage::Symbols: return "Symbols";
        case FailureStage::Unsolvable: return "Unsolvable";
    }
    return "Unknown";
}

struct StageOutcome {
    std::string profileName;
    bool rectified = false;
    bool hasWalls = false;
    bool hasStartAndExit = false;
    bool solvableRaw = false;
    bool solvableAfterRepair = false;
    FailureStage failureStage = FailureStage::None;
};

inline FailureStage classifyFailureStage(const StageOutcome& outcome) noexcept {
    if (!outcome.rectified) return FailureStage::Rectify;
    if (!outcome.hasWalls) return FailureStage::Vectorize;
    if (!outcome.hasStartAndExit) return FailureStage::Symbols;
    if (!outcome.solvableRaw && !outcome.solvableAfterRepair) return FailureStage::Unsolvable;
    return FailureStage::None;
}

namespace detail {

class StressRng {
public:
    explicit StressRng(std::uint64_t seedVal = 1) noexcept : state_(seedVal) {}

    std::uint64_t nextU64() noexcept {
        state_ += 0x9E3779B97F4A7C15ULL;
        std::uint64_t x = state_;
        x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
        x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
        return x ^ (x >> 31);
    }

    float nextFloat() noexcept {
        constexpr double kInv2Pow53 = 1.0 / 9007199254740992.0;
        return static_cast<float>(static_cast<double>(nextU64() >> 11) * kInv2Pow53);
    }

    float nextRange(float lo, float hi) noexcept { return lo + (hi - lo) * nextFloat(); }

    float nextGaussian() noexcept {
        if (hasSpare_) {
            hasSpare_ = false;
            return spare_;
        }
        constexpr float kTwoPi = 6.28318530717958647692f;
        const float u1 = std::max(1e-6f, nextFloat());
        const float u2 = nextFloat();
        const float mag = std::sqrt(-2.0f * std::log(u1));
        const float ang = kTwoPi * u2;
        spare_ = mag * std::sin(ang);
        hasSpare_ = true;
        return mag * std::cos(ang);
    }

private:
    std::uint64_t state_ = 1;
    float spare_ = 0.0f;
    bool hasSpare_ = false;
};

inline Image applyBoxBlur(const Image& src, int radius) {
    const int rad = std::clamp(radius, 0, 4);
    if (rad <= 0 || src.width <= 0 || src.height <= 0 || src.channels <= 0) return src;

    const int w = src.width;
    const int h = src.height;
    const int nc = src.channels;
    const std::uint8_t* const sData = src.data.data();
    Image horiz(w, h, nc);
    std::uint8_t* const hData = horiz.data.data();

    for (int y = 0; y < h; ++y) {
        const std::size_t rowBase = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) * nc;
        for (int x = 0; x < w; ++x) {
            const int x0 = (x - rad > 0) ? (x - rad) : 0;
            const int x1 = (x + rad < w - 1) ? (x + rad) : (w - 1);
            const float inv = 1.0f / static_cast<float>(x1 - x0 + 1);
            const std::size_t dstOff = rowBase + static_cast<std::size_t>(x) * nc;
            for (int c = 0; c < nc; ++c) {
                int acc = 0;
                for (int kx = x0; kx <= x1; ++kx) {
                    acc += sData[rowBase + static_cast<std::size_t>(kx) * nc + c];
                }
                hData[dstOff + c] = clampByte(static_cast<float>(acc) * inv);
            }
        }
    }

    Image out(w, h, nc);
    std::uint8_t* const oData = out.data.data();
    const std::size_t rowStride = static_cast<std::size_t>(w) * nc;
    for (int y = 0; y < h; ++y) {
        const int y0 = (y - rad > 0) ? (y - rad) : 0;
        const int y1 = (y + rad < h - 1) ? (y + rad) : (h - 1);
        const float inv = 1.0f / static_cast<float>(y1 - y0 + 1);
        const std::size_t dstRow = static_cast<std::size_t>(y) * rowStride;
        for (int x = 0; x < w; ++x) {
            const std::size_t colOff = static_cast<std::size_t>(x) * nc;
            for (int c = 0; c < nc; ++c) {
                int acc = 0;
                for (int ky = y0; ky <= y1; ++ky) {
                    acc += hData[static_cast<std::size_t>(ky) * rowStride + colOff + c];
                }
                oData[dstRow + colOff + c] = clampByte(static_cast<float>(acc) * inv);
            }
        }
    }
    return out;
}

inline Image applyPerspectiveSkew(const Image& src, float jitterPx, std::uint64_t seed) {
    if (jitterPx <= 0.0f || src.width < 16 || src.height < 16 || src.channels <= 0) return src;

    const int w = src.width;
    const int h = src.height;
    const int nc = src.channels;
    const float fw = static_cast<float>(w - 1);
    const float fh = static_cast<float>(h - 1);
    const float minDim = static_cast<float>(std::min(w, h));
    const float maxJitter = std::min(jitterPx, minDim * 0.12f);
    const float insetX = std::clamp(maxJitter + minDim * 0.04f, 6.0f, fw * 0.22f);
    const float insetY = std::clamp(maxJitter + minDim * 0.04f, 6.0f, fh * 0.22f);

    StressRng rng(seed ^ 0x517CC1B727220A95ULL);
    const auto jittered = [&](float bx, float by) noexcept -> Point {
        const float px = std::clamp(bx + rng.nextRange(-maxJitter, maxJitter), 3.0f, fw - 3.0f);
        const float py = std::clamp(by + rng.nextRange(-maxJitter, maxJitter), 3.0f, fh - 3.0f);
        return {px, py};
    };

    const Point dstQuad[4] = {
        jittered(insetX, insetY),
        jittered(fw - insetX, insetY),
        jittered(fw - insetX, fh - insetY),
        jittered(insetX, fh - insetY),
    };
    const Point srcCorners[4] = {{0.0f, 0.0f}, {fw, 0.0f}, {fw, fh}, {0.0f, fh}};
    const Mat3 dstToSrc = computeHomography(dstQuad, srcCorners);

    static constexpr std::uint8_t kDeskRgb[3] = {26, 28, 32};
    Image out(w, h, nc);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const Point sp = applyHomography(dstToSrc, static_cast<float>(x), static_cast<float>(y));
            if (sp.x >= 0.0f && sp.x <= fw && sp.y >= 0.0f && sp.y <= fh) {
                for (int c = 0; c < nc; ++c) out.set(x, y, c, clampByte(src.sample(sp.x, sp.y, c)));
            } else {
                for (int c = 0; c < nc; ++c) {
                    out.set(x, y, c, nc >= 3 ? kDeskRgb[c < 3 ? c : 0] : std::uint8_t{28});
                }
            }
        }
    }
    return out;
}

inline const std::array<std::array<float, 8>, 8>& dctBasis8() noexcept {
    static const std::array<std::array<float, 8>, 8> kBasis = [] {
        std::array<std::array<float, 8>, 8> t{};
        constexpr double kPi = 3.14159265358979323846;
        const double invSqrt8 = 1.0 / std::sqrt(8.0);
        const double scale = 0.5; // sqrt(2/8)
        for (int k = 0; k < 8; ++k) {
            const double alpha = (k == 0) ? invSqrt8 : scale;
            for (int n = 0; n < 8; ++n) {
                t[static_cast<std::size_t>(k)][static_cast<std::size_t>(n)] =
                    static_cast<float>(alpha * std::cos(kPi * (2.0 * n + 1.0) * k / 16.0));
            }
        }
        return t;
    }();
    return kBasis;
}

inline void applyJpegQuant(Image& img, float quantStep) {
    if (quantStep <= 0.0f || img.width <= 0 || img.height <= 0 || img.channels <= 0) return;

    const auto& basis = dctBasis8();
    const int w = img.width;
    const int h = img.height;
    const int nc = img.channels;
    std::uint8_t* const raw = img.data.data();

    float qTable[8][8];
    float invQTable[8][8];
    for (int v = 0; v < 8; ++v) {
        for (int u = 0; u < 8; ++u) {
            const float q = quantStep * (1.0f + 0.15f * static_cast<float>(u + v));
            qTable[v][u] = q;
            invQTable[v][u] = 1.0f / q;
        }
    }

    float block[8][8];
    float temp[8][8];
    float coeff[8][8];

    for (int by = 0; by < h; by += 8) {
        for (int bx = 0; bx < w; bx += 8) {
            for (int c = 0; c < nc; ++c) {
                for (int r = 0; r < 8; ++r) {
                    const int sy = (by + r < h) ? (by + r) : (h - 1);
                    const std::size_t rowOff = static_cast<std::size_t>(sy) * static_cast<std::size_t>(w);
                    for (int col = 0; col < 8; ++col) {
                        const int sx = (bx + col < w) ? (bx + col) : (w - 1);
                        block[r][col] =
                            static_cast<float>(raw[(rowOff + static_cast<std::size_t>(sx)) * nc + c]) - 128.0f;
                    }
                }

                // Forward 1D DCT along rows
                for (int r = 0; r < 8; ++r) {
                    const float* const row = block[r];
                    for (int u = 0; u < 8; ++u) {
                        const float* const b = basis[static_cast<std::size_t>(u)].data();
                        temp[r][u] = row[0] * b[0] + row[1] * b[1] + row[2] * b[2] + row[3] * b[3] +
                                     row[4] * b[4] + row[5] * b[5] + row[6] * b[6] + row[7] * b[7];
                    }
                }
                // Forward 1D DCT along columns + quantization
                for (int u = 0; u < 8; ++u) {
                    for (int v = 0; v < 8; ++v) {
                        const float* const b = basis[static_cast<std::size_t>(v)].data();
                        const float acc = temp[0][u] * b[0] + temp[1][u] * b[1] + temp[2][u] * b[2] +
                                          temp[3][u] * b[3] + temp[4][u] * b[4] + temp[5][u] * b[5] +
                                          temp[6][u] * b[6] + temp[7][u] * b[7];
                        coeff[v][u] = std::round(acc * invQTable[v][u]) * qTable[v][u];
                    }
                }

                // Inverse 1D DCT along columns
                for (int u = 0; u < 8; ++u) {
                    for (int r = 0; r < 8; ++r) {
                        temp[r][u] = coeff[0][u] * basis[0][r] + coeff[1][u] * basis[1][r] +
                                     coeff[2][u] * basis[2][r] + coeff[3][u] * basis[3][r] +
                                     coeff[4][u] * basis[4][r] + coeff[5][u] * basis[5][r] +
                                     coeff[6][u] * basis[6][r] + coeff[7][u] * basis[7][r];
                    }
                }
                // Inverse 1D DCT along rows + store back
                for (int r = 0; r < 8; ++r) {
                    const int dy = by + r;
                    if (dy >= h) break;
                    const float* const row = temp[r];
                    const std::size_t rowOff = static_cast<std::size_t>(dy) * static_cast<std::size_t>(w);
                    for (int col = 0; col < 8; ++col) {
                        const int dx = bx + col;
                        if (dx >= w) break;
                        const float acc = row[0] * basis[0][col] + row[1] * basis[1][col] +
                                          row[2] * basis[2][col] + row[3] * basis[3][col] +
                                          row[4] * basis[4][col] + row[5] * basis[5][col] +
                                          row[6] * basis[6][col] + row[7] * basis[7][col];
                        raw[(rowOff + static_cast<std::size_t>(dx)) * nc + c] = clampByte(acc + 128.0f);
                    }
                }
            }
        }
    }
}

} // namespace detail

inline Image applyPhotoStress(const Image& clean, const PhotoStressProfile& profile) {
    if (clean.width <= 0 || clean.height <= 0 || clean.channels <= 0 || clean.data.empty()) {
        return clean;
    }

    Image out = clean;

    // 1. Marker bleed / mild defocus
    if (profile.blurRadius > 0) {
        out = detail::applyBoxBlur(out, profile.blurRadius);
    }

    // 2. Perspective skew on a dark desk background
    if (profile.perspectiveJitterPx > 0.0f) {
        out = detail::applyPerspectiveSkew(out, profile.perspectiveJitterPx, profile.seed);
    }

    // 3. Photometric effects: illumination gradient, soft shadow blob, warm indoor cast, sensor noise
    const float gradStrength = std::clamp(profile.illumGradient, 0.0f, 0.85f);
    const float shadowStrength = std::clamp(profile.shadowDarkness, 0.0f, 0.85f);
    const float warmStrength = std::clamp(profile.warmCast, 0.0f, 1.0f);
    const float noiseSigma = std::max(0.0f, profile.sensorNoise);

    if (gradStrength > 0.0f || shadowStrength > 0.0f || warmStrength > 0.0f || noiseSigma > 0.0f) {
        detail::StressRng geomRng(profile.seed ^ 0xA24BAED4963EE407ULL);
        constexpr float kTwoPi = 6.28318530717958647692f;
        const float angle = geomRng.nextFloat() * kTwoPi;
        const float dirX = std::cos(angle);
        const float dirY = std::sin(angle);

        const int cornerChoice = static_cast<int>(geomRng.nextU64() & 3ULL);
        const float sxFrac = (cornerChoice & 1) ? 0.76f : 0.24f;
        const float syFrac = (cornerChoice & 2) ? 0.76f : 0.24f;
        const float shadowCx = sxFrac * static_cast<float>(out.width - 1);
        const float shadowCy = syFrac * static_cast<float>(out.height - 1);
        const float invRx = 1.0f / std::max(1.0f, out.width * 0.28f);
        const float invRy = 1.0f / std::max(1.0f, out.height * 0.24f);

        const float gainR = 1.0f + 0.12f * warmStrength;
        const float gainG = 1.0f - 0.04f * warmStrength;
        const float gainB = 1.0f - 0.42f * warmStrength;
        const float biasR = 8.0f * warmStrength;
        const float biasG = 2.0f * warmStrength;
        const float biasB = -6.0f * warmStrength;

        detail::StressRng noiseRng(profile.seed ^ 0x9FB21C651E98DF25ULL);
        const float invW = out.width > 1 ? 2.0f / static_cast<float>(out.width - 1) : 0.0f;
        const float invH = out.height > 1 ? 2.0f / static_cast<float>(out.height - 1) : 0.0f;
        const int nc = out.channels;
        std::uint8_t* const raw = out.data.data();

        for (int y = 0; y < out.height; ++y) {
            const float ny = static_cast<float>(y) * invH - 1.0f;
            const float sdy = (static_cast<float>(y) - shadowCy) * invRy;
            const float sdy2 = sdy * sdy;
            const std::size_t rowOff =
                static_cast<std::size_t>(y) * static_cast<std::size_t>(out.width) * nc;
            for (int x = 0; x < out.width; ++x) {
                float lightScale = 1.0f;
                if (gradStrength > 0.0f) {
                    const float nx = static_cast<float>(x) * invW - 1.0f;
                    const float proj = std::clamp(0.5f + 0.3535534f * (nx * dirX + ny * dirY), 0.0f, 1.0f);
                    lightScale *= (1.0f - gradStrength * proj);
                }
                if (shadowStrength > 0.0f) {
                    const float sdx = (static_cast<float>(x) - shadowCx) * invRx;
                    lightScale *= (1.0f - shadowStrength * std::exp(-(sdx * sdx + sdy2)));
                }

                std::uint8_t* const px = raw + rowOff + static_cast<std::size_t>(x) * nc;
                for (int c = 0; c < nc; ++c) {
                    float v = static_cast<float>(px[c]) * lightScale;
                    if (warmStrength > 0.0f && nc >= 3) {
                        if (c == 0) v = v * gainR + biasR;
                        else if (c == 1) v = v * gainG + biasG;
                        else if (c == 2) v = v * gainB + biasB;
                    }
                    if (noiseSigma > 0.0f) {
                        v += noiseRng.nextGaussian() * noiseSigma;
                    }
                    px[c] = clampByte(v);
                }
            }
        }
    }

    // 4. 8x8 JPEG-like DCT quantization
    if (profile.jpegQuantStep > 0.0f) {
        detail::applyJpegQuant(out, profile.jpegQuantStep);
    }

    return out;
}

inline std::vector<PhotoStressProfile> standardStressProfiles() {
    std::vector<PhotoStressProfile> profiles;
    profiles.reserve(9);

    {
        PhotoStressProfile p;
        p.name = "clean_baseline";
        p.seed = 101;
        profiles.push_back(p);
    }
    {
        PhotoStressProfile p;
        p.name = "uneven_lighting";
        p.illumGradient = 0.42f;
        p.seed = 202;
        profiles.push_back(p);
    }
    {
        PhotoStressProfile p;
        p.name = "warm_indoor_cast";
        p.warmCast = 0.55f;
        p.seed = 303;
        profiles.push_back(p);
    }
    {
        PhotoStressProfile p;
        p.name = "shadow_corner";
        p.shadowDarkness = 0.45f;
        p.seed = 404;
        profiles.push_back(p);
    }
    {
        PhotoStressProfile p;
        p.name = "perspective_skew";
        p.perspectiveJitterPx = 10.0f;
        p.seed = 505;
        profiles.push_back(p);
    }
    {
        PhotoStressProfile p;
        p.name = "camera_noise";
        p.sensorNoise = 12.0f;
        p.seed = 606;
        profiles.push_back(p);
    }
    {
        PhotoStressProfile p;
        p.name = "marker_bleed";
        p.blurRadius = 1;
        p.seed = 707;
        profiles.push_back(p);
    }
    {
        PhotoStressProfile p;
        p.name = "jpeg_compression";
        p.jpegQuantStep = 24.0f;
        p.seed = 808;
        profiles.push_back(p);
    }
    {
        PhotoStressProfile p;
        p.name = "combined_phone";
        p.illumGradient = 0.25f;
        p.shadowDarkness = 0.22f;
        p.warmCast = 0.30f;
        p.perspectiveJitterPx = 7.0f;
        p.sensorNoise = 6.0f;
        p.blurRadius = 1;
        p.jpegQuantStep = 12.0f;
        p.seed = 909;
        profiles.push_back(p);
    }

    return profiles;
}

} // namespace IKore::cv
