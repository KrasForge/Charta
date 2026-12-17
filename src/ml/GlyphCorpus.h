#pragma once

#include "core/sim/Simulation.h"
#include "cv/Vectorize.h"
#include "ml/GlyphNet.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace IKore::ml {

enum class GlyphShape { Circle, Square, Triangle, Cross, Plus, Bar };

struct GlyphClassDef {
    GlyphShape shape;
    std::string label;
};

inline std::vector<GlyphClassDef> glyphVocabulary() {
    return {
        {GlyphShape::Circle, "coin"},
        {GlyphShape::Square, "exit"},
        {GlyphShape::Triangle, "player"},
        {GlyphShape::Cross, "enemy"},
        {GlyphShape::Plus, "key"},
        {GlyphShape::Bar, "switch"},
    };
}

namespace detail {

template <typename StampFn>
inline void rasterLine(float x0, float y0, float x1, float y1, StampFn&& stamp) {
    int cx = static_cast<int>(std::lround(x0));
    int cy = static_cast<int>(std::lround(y0));
    const int tx = static_cast<int>(std::lround(x1));
    const int ty = static_cast<int>(std::lround(y1));
    const int dx = std::abs(tx - cx);
    const int dy = -std::abs(ty - cy);
    const int sx = cx < tx ? 1 : -1;
    const int sy = cy < ty ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        stamp(cx, cy);
        if (cx == tx && cy == ty) break;
        const int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            cx += sx;
        }
        if (e2 <= dx) {
            err += dx;
            cy += sy;
        }
    }
}

inline void stampSquare(cv::Mask& mask, int cx, int cy, int half) {
    for (int dy = -half; dy <= half; ++dy) {
        for (int dx = -half; dx <= half; ++dx) mask.set(cx + dx, cy + dy, 1);
    }
}

} // namespace detail

inline cv::Mask renderShape(GlyphShape shape, int W, float cx, float cy, float r, int th, float rot) {
    cv::Mask canvas(W, W);
    const float c = std::cos(rot);
    const float s = std::sin(rot);
    const auto xform = [&](float lx, float ly) -> std::pair<float, float> {
        return {cx + lx * c - ly * s, cy + lx * s + ly * c};
    };
    const auto drawSeg = [&](std::pair<float, float> a, std::pair<float, float> b) {
        detail::rasterLine(a.first, a.second, b.first, b.second,
                           [&](int x, int y) { detail::stampSquare(canvas, x, y, th); });
    };

    switch (shape) {
        case GlyphShape::Circle: {
            constexpr float kStep = 6.28318530718f / 48.0f;
            for (int k = 0; k < 48; ++k) {
                const float a = k * kStep;
                detail::stampSquare(canvas, static_cast<int>(std::lround(cx + r * std::cos(a))),
                                    static_cast<int>(std::lround(cy + r * std::sin(a))), th);
            }
            break;
        }
        case GlyphShape::Square: {
            const std::pair<float, float> v[4] = {xform(-r, -r), xform(r, -r), xform(r, r), xform(-r, r)};
            for (int i = 0; i < 4; ++i) drawSeg(v[i], v[(i + 1) % 4]);
            break;
        }
        case GlyphShape::Triangle: {
            const std::pair<float, float> v[3] = {xform(0.0f, -r), xform(-r, r), xform(r, r)};
            for (int i = 0; i < 3; ++i) drawSeg(v[i], v[(i + 1) % 3]);
            break;
        }
        case GlyphShape::Cross:
            drawSeg(xform(-r, -r), xform(r, r));
            drawSeg(xform(r, -r), xform(-r, r));
            break;
        case GlyphShape::Plus:
            drawSeg(xform(-r, 0.0f), xform(r, 0.0f));
            drawSeg(xform(0.0f, -r), xform(0.0f, r));
            break;
        case GlyphShape::Bar:
            drawSeg(xform(-r, 0.0f), xform(r, 0.0f));
            break;
    }
    return canvas;
}

inline cv::Mask renderVariedShape(GlyphShape shape, int W, sim::DeterministicRng& rng, int noisePixels = 0) {
    const float cx = W * 0.5f + static_cast<float>(rng.nextInt(-4, 4));
    const float cy = W * 0.5f + static_cast<float>(rng.nextInt(-4, 4));
    const float radius = 10.0f + static_cast<float>(rng.nextInt(0, 6));
    const int stroke = 1 + rng.nextInt(0, 1);
    const float angle = (rng.nextFloat() - 0.5f) * 0.5f;
    cv::Mask out = renderShape(shape, W, cx, cy, radius, stroke, angle);
    if (noisePixels > 0) {
        const int lo = W / 4;
        const int hi = W - lo;
        for (int i = 0; i < noisePixels; ++i) out.set(rng.nextInt(lo, hi), rng.nextInt(lo, hi), 1);
    }
    return out;
}

struct GlyphSample {
    std::vector<float> features;
    int label = -1;
    std::string labelName;
};

struct GlyphDataset {
    std::vector<GlyphSample> samples;
    std::vector<std::string> labels;

    std::vector<std::vector<float>> featureMatrix() const {
        std::vector<std::vector<float>> rows;
        rows.reserve(samples.size());
        for (const auto& s : samples) rows.push_back(s.features);
        return rows;
    }

    std::vector<int> targets() const {
        std::vector<int> ids;
        ids.reserve(samples.size());
        for (const auto& s : samples) ids.push_back(s.label);
        return ids;
    }

    int numClasses() const noexcept { return static_cast<int>(labels.size()); }
};

struct CorpusParams {
    int imageSize = 48;
    int featureSize = 12;
    int perClass = 80;
    int noisePixels = 6;
    std::uint64_t seed = 1;
};

inline GlyphDataset buildCorpus(const CorpusParams& params = {},
                                const std::vector<GlyphClassDef>& vocab = glyphVocabulary()) {
    GlyphDataset data;
    data.labels.reserve(vocab.size());
    data.samples.reserve(vocab.size() * static_cast<std::size_t>(std::max(0, params.perClass)));
    for (const auto& def : vocab) data.labels.push_back(def.label);

    for (std::size_t k = 0; k < vocab.size(); ++k) {
        sim::DeterministicRng rng(params.seed + static_cast<std::uint64_t>(k) * 10007ULL + 1ULL);
        for (int n = 0; n < params.perClass; ++n) {
            const cv::Mask glyph = renderVariedShape(vocab[k].shape, params.imageSize, rng, params.noisePixels);
            data.samples.push_back({normalizeGlyph(glyph, params.featureSize), static_cast<int>(k),
                                    vocab[k].label});
        }
    }
    return data;
}

struct DatasetSplit {
    GlyphDataset train;
    GlyphDataset test;
};

inline DatasetSplit splitCorpus(const GlyphDataset& ds, float trainFrac = 0.7f, std::uint64_t seed = 1) {
    DatasetSplit split;
    split.train.labels = ds.labels;
    split.test.labels = ds.labels;
    const int kCount = ds.numClasses();

    for (int k = 0; k < kCount; ++k) {
        std::vector<std::size_t> bucket;
        for (std::size_t i = 0; i < ds.samples.size(); ++i) {
            if (ds.samples[i].label == k) bucket.push_back(i);
        }
        sim::DeterministicRng rng(seed + static_cast<std::uint64_t>(k) * 7919ULL + 5ULL);
        for (std::size_t i = bucket.size(); i > 1; --i) {
            const auto pick = static_cast<std::size_t>(rng.nextInt(0, static_cast<int>(i - 1)));
            std::swap(bucket[i - 1], bucket[pick]);
        }
        const auto cutoff = static_cast<std::size_t>(static_cast<float>(bucket.size()) * trainFrac);
        for (std::size_t i = 0; i < bucket.size(); ++i) {
            auto& target = (i < cutoff) ? split.train : split.test;
            target.samples.push_back(ds.samples[bucket[i]]);
        }
    }
    return split;
}

inline GlyphClassifier trainClassifier(const GlyphDataset& train, int epochs = 400, float lr = 0.5f,
                                       std::uint64_t seed = 1) {
    GlyphClassifier model;
    model.train(train.featureMatrix(), train.targets(), train.labels, epochs, lr, seed);
    return model;
}

struct AccuracyReport {
    int total = 0;
    int correct = 0;
    double overall = 0.0;
    std::vector<int> classTotal;
    std::vector<int> classCorrect;
    std::vector<double> classAccuracy;
    std::vector<std::vector<int>> confusion;

    double minClassAccuracy() const noexcept {
        double worst = 1.0;
        bool seen = false;
        for (std::size_t k = 0; k < classAccuracy.size(); ++k) {
            if (classTotal[k] <= 0) continue;
            seen = true;
            worst = std::min(worst, classAccuracy[k]);
        }
        return seen ? worst : 1.0;
    }
};

inline AccuracyReport evaluate(const GlyphClassifier& clf, const GlyphDataset& test) {
    AccuracyReport rep;
    const int kCount = test.numClasses();
    rep.classTotal.assign(static_cast<std::size_t>(kCount), 0);
    rep.classCorrect.assign(static_cast<std::size_t>(kCount), 0);
    rep.classAccuracy.assign(static_cast<std::size_t>(kCount), 0.0);
    rep.confusion.assign(static_cast<std::size_t>(kCount), std::vector<int>(static_cast<std::size_t>(kCount), 0));

    for (const auto& sample : test.samples) {
        const auto pred = clf.classify(sample.features, 0.0f);
        ++rep.total;
        if (sample.label >= 0 && sample.label < kCount) {
            const auto t = static_cast<std::size_t>(sample.label);
            ++rep.classTotal[t];
            if (pred.index >= 0 && pred.index < kCount) ++rep.confusion[t][static_cast<std::size_t>(pred.index)];
            if (pred.index == sample.label) {
                ++rep.correct;
                ++rep.classCorrect[t];
            }
        }
    }
    rep.overall = rep.total > 0 ? static_cast<double>(rep.correct) / rep.total : 0.0;
    for (int k = 0; k < kCount; ++k) {
        const auto idx = static_cast<std::size_t>(k);
        rep.classAccuracy[idx] =
            rep.classTotal[idx] > 0 ? static_cast<double>(rep.classCorrect[idx]) / rep.classTotal[idx] : 0.0;
    }
    return rep;
}

} // namespace IKore::ml
