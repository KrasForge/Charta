#pragma once

#include "core/sim/Simulation.h"
#include "cv/Vectorize.h"
#include "ml/GlyphCorpus.h"
#include "ml/GlyphNet.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace IKore::ml {

enum class Symbol { Start = 0, Exit, Enemy, Coin, Plus, KeyDoor, Hazard };

inline const std::vector<std::string>& symbolLabels() {
    static const std::vector<std::string> kNames = {
        "start", "exit", "enemy", "coin", "plus", "keydoor", "hazard",
    };
    return kNames;
}

inline int symbolCount() noexcept { return static_cast<int>(symbolLabels().size()); }

namespace detail {

inline void stampRound(cv::Mask& mask, int cx, int cy, int rad) {
    const int r = std::max(0, rad);
    const int r2 = r * r + 1;
    for (int dy = -r; dy <= r; ++dy) {
        for (int dx = -r; dx <= r; ++dx) {
            if (dx * dx + dy * dy <= r2) mask.set(cx + dx, cy + dy, 1);
        }
    }
}

inline void strokeRing(cv::Mask& mask, float cx, float cy, float radius, int thick, float wobble,
                       sim::DeterministicRng& rng) {
    constexpr int kSteps = 56;
    constexpr float kDelta = 6.28318530718f / kSteps;
    for (int i = 0; i < kSteps; ++i) {
        const float ang = i * kDelta;
        const float rr = radius + (wobble > 0.0f ? (rng.nextFloat() - 0.5f) * wobble : 0.0f);
        stampRound(mask, static_cast<int>(std::lround(cx + rr * std::cos(ang))),
                   static_cast<int>(std::lround(cy + rr * std::sin(ang))), thick);
    }
}

} // namespace detail

struct RenderParams {
    float cx = 0.0f;
    float cy = 0.0f;
    float r = 10.0f;
    int th = 1;
    float rot = 0.0f;
    float wobble = 0.0f;
};

inline cv::Mask renderSymbol(Symbol sym, int W, const RenderParams& p, sim::DeterministicRng& rng) {
    cv::Mask canvas(W, W);
    const float cs = std::cos(p.rot);
    const float sn = std::sin(p.rot);
    const auto jitter = [&]() { return p.wobble > 0.0f ? (rng.nextFloat() - 0.5f) * p.wobble : 0.0f; };
    const auto toCanvas = [&](float lx, float ly) -> std::pair<float, float> {
        return {p.cx + lx * cs - ly * sn + jitter(), p.cy + lx * sn + ly * cs + jitter()};
    };
    const auto drawSeg = [&](std::pair<float, float> a, std::pair<float, float> b) {
        detail::rasterLine(a.first, a.second, b.first, b.second,
                           [&](int x, int y) { detail::stampRound(canvas, x, y, p.th); });
    };
    const auto drawPoly = [&](const std::pair<float, float>* pts, int n) {
        for (int i = 0; i < n; ++i) drawSeg(pts[i], pts[(i + 1) % n]);
    };

    const float rad = p.r;
    switch (sym) {
        case Symbol::Coin:
            detail::strokeRing(canvas, p.cx, p.cy, rad, p.th, p.wobble, rng);
            break;
        case Symbol::Plus:
            drawSeg(toCanvas(-rad, 0.0f), toCanvas(rad, 0.0f));
            drawSeg(toCanvas(0.0f, -rad), toCanvas(0.0f, rad));
            break;
        case Symbol::Enemy:
            drawSeg(toCanvas(-rad, -rad), toCanvas(rad, rad));
            drawSeg(toCanvas(-rad, rad), toCanvas(rad, -rad));
            break;
        case Symbol::Exit: {
            const std::pair<float, float> v[4] = {
                toCanvas(-rad, -rad), toCanvas(rad, -rad), toCanvas(rad, rad), toCanvas(-rad, rad)};
            drawPoly(v, 4);
            break;
        }
        case Symbol::Start: {
            const std::pair<float, float> v[3] = {
                toCanvas(0.0f, -rad), toCanvas(-rad, rad), toCanvas(rad, rad)};
            drawPoly(v, 3);
            break;
        }
        case Symbol::Hazard: {
            const std::pair<float, float> v[4] = {
                toCanvas(0.0f, -rad), toCanvas(rad, 0.0f), toCanvas(0.0f, rad), toCanvas(-rad, 0.0f)};
            drawPoly(v, 4);
            break;
        }
        case Symbol::KeyDoor: {
            const auto head = toCanvas(0.0f, -rad * 0.5f);
            detail::strokeRing(canvas, head.first, head.second, rad * 0.5f, p.th, p.wobble, rng);
            drawSeg(toCanvas(0.0f, 0.0f), toCanvas(0.0f, rad));
            break;
        }
    }
    return canvas;
}

inline RenderParams sampleParams(int W, sim::DeterministicRng& rng) {
    RenderParams p;
    p.cx = W * 0.5f + static_cast<float>(rng.nextInt(-5, 5));
    p.cy = W * 0.5f + static_cast<float>(rng.nextInt(-5, 5));
    p.r = 9.0f + static_cast<float>(rng.nextInt(0, 8));
    p.th = 1 + rng.nextInt(0, 1);
    p.rot = (rng.nextFloat() - 0.5f) * 0.7f;
    p.wobble = rng.nextFloat() * 2.6f;
    return p;
}

struct Dataset {
    std::vector<std::vector<float>> X;
    std::vector<int> y;
    std::vector<std::string> labels;

    int size() const noexcept { return static_cast<int>(X.size()); }
};

inline Dataset makeDataset(std::uint64_t seed, int perClass, int W = 48, int featSize = 12) {
    Dataset ds;
    ds.labels = symbolLabels();
    const int kCount = symbolCount();
    ds.X.reserve(static_cast<std::size_t>(kCount) * static_cast<std::size_t>(std::max(0, perClass)));
    ds.y.reserve(ds.X.capacity());
    for (int k = 0; k < kCount; ++k) {
        sim::DeterministicRng rng(seed + static_cast<std::uint64_t>(k) * 1000003ULL);
        for (int i = 0; i < perClass; ++i) {
            const RenderParams p = sampleParams(W, rng);
            ds.X.push_back(normalizeGlyph(renderSymbol(static_cast<Symbol>(k), W, p, rng), featSize));
            ds.y.push_back(k);
        }
    }
    return ds;
}

class HeuristicClassifier {
public:
    struct Result {
        int index = -1;
        std::string label;
        float confidence = 0.0f;
        bool lowConfidence = true;
    };

    void fitCanonical(int perClass = 24, int W = 48, int featSize = 12, std::uint64_t seed = 777) {
        labels_ = symbolLabels();
        dim_ = featSize * featSize;
        prototypes_.assign(labels_.size(), std::vector<float>(static_cast<std::size_t>(dim_), 0.0f));
        const float denom = static_cast<float>(std::max(1, perClass));
        for (int k = 0; k < symbolCount(); ++k) {
            sim::DeterministicRng rng(seed + static_cast<std::uint64_t>(k) * 7919ULL);
            auto& mean = prototypes_[static_cast<std::size_t>(k)];
            for (int i = 0; i < perClass; ++i) {
                RenderParams p = sampleParams(W, rng);
                p.wobble *= 0.4f;
                const auto vec = normalizeGlyph(renderSymbol(static_cast<Symbol>(k), W, p, rng), featSize);
                for (int d = 0; d < dim_; ++d) mean[static_cast<std::size_t>(d)] += vec[static_cast<std::size_t>(d)];
            }
            for (float& v : mean) v /= denom;
        }
    }

    Result classify(const std::vector<float>& features, float minConfidence = 0.5f) const {
        if (prototypes_.empty()) return {};
        float bestD = std::numeric_limits<float>::max();
        float runnerUp = std::numeric_limits<float>::max();
        int bestIdx = 0;
        const int usable = std::min(dim_, static_cast<int>(features.size()));

        for (std::size_t c = 0; c < prototypes_.size(); ++c) {
            float distSq = 0.0f;
            for (int i = 0; i < usable; ++i) {
                const float diff = features[static_cast<std::size_t>(i)] - prototypes_[c][static_cast<std::size_t>(i)];
                distSq += diff * diff;
            }
            if (distSq < bestD) {
                runnerUp = bestD;
                bestD = distSq;
                bestIdx = static_cast<int>(c);
            } else if (distSq < runnerUp) {
                runnerUp = distSq;
            }
        }
        const float sum = bestD + runnerUp;
        const float conf = std::min(1.0f, sum > 1e-9f ? (runnerUp - bestD) / sum + 0.5f : 0.5f);
        return {bestIdx, labels_[static_cast<std::size_t>(bestIdx)], conf, conf < minConfidence};
    }

    Result classifyGlyph(const cv::Mask& mask, int featSize = 12, float minConfidence = 0.5f) const {
        return classify(normalizeGlyph(mask, featSize), minConfidence);
    }

    bool ready() const noexcept { return !prototypes_.empty(); }

private:
    std::vector<std::vector<float>> prototypes_;
    std::vector<std::string> labels_;
    int dim_ = 0;
};

struct ConfusionMatrix {
    std::vector<std::string> labels;
    std::vector<std::vector<int>> counts;

    explicit ConfusionMatrix(const std::vector<std::string>& names = {})
        : labels(names), counts(names.size(), std::vector<int>(names.size(), 0)) {}

    void add(int trueClass, int predClass) {
        const int n = static_cast<int>(counts.size());
        if (trueClass < 0 || predClass < 0 || trueClass >= n || predClass >= n) return;
        ++counts[static_cast<std::size_t>(trueClass)][static_cast<std::size_t>(predClass)];
    }

    int total() const noexcept {
        int acc = 0;
        for (const auto& row : counts) {
            for (int v : row) acc += v;
        }
        return acc;
    }

    int correct() const noexcept {
        int acc = 0;
        for (std::size_t i = 0; i < counts.size(); ++i) acc += counts[i][i];
        return acc;
    }

    double accuracy() const noexcept {
        const int n = total();
        return n > 0 ? static_cast<double>(correct()) / n : 0.0;
    }

    double recall(int c) const noexcept {
        const auto idx = static_cast<std::size_t>(c);
        int rowSum = 0;
        for (int v : counts[idx]) rowSum += v;
        return rowSum > 0 ? static_cast<double>(counts[idx][idx]) / rowSum : 0.0;
    }

    double precision(int c) const noexcept {
        const auto idx = static_cast<std::size_t>(c);
        int colSum = 0;
        for (const auto& row : counts) colSum += row[idx];
        return colSum > 0 ? static_cast<double>(counts[idx][idx]) / colSum : 0.0;
    }

    double minRecall(int* worstClass = nullptr) const noexcept {
        if (counts.empty()) {
            if (worstClass) *worstClass = -1;
            return 0.0;
        }
        double lowest = 2.0;
        int worst = -1;
        for (std::size_t c = 0; c < counts.size(); ++c) {
            const double r = recall(static_cast<int>(c));
            if (r < lowest) {
                lowest = r;
                worst = static_cast<int>(c);
            }
        }
        if (worstClass) *worstClass = worst;
        return lowest;
    }

    std::string report() const {
        std::string out = "confusion (rows=true, cols=pred):\n";
        for (std::size_t r = 0; r < counts.size(); ++r) {
            out += labels[r] + ": ";
            for (int v : counts[r]) out += std::to_string(v) + ' ';
            out += "| recall=" + std::to_string(static_cast<int>(std::lround(recall(static_cast<int>(r)) * 100.0))) +
                   "%\n";
        }
        return out;
    }
};

inline ConfusionMatrix evaluate(const GlyphClassifier& clf, const Dataset& holdout) {
    ConfusionMatrix cm(holdout.labels);
    for (int i = 0; i < holdout.size(); ++i) {
        const auto idx = static_cast<std::size_t>(i);
        cm.add(holdout.y[idx], clf.classify(holdout.X[idx], 0.0f).index);
    }
    return cm;
}

inline ConfusionMatrix evaluateHeuristic(const HeuristicClassifier& clf, const Dataset& holdout) {
    ConfusionMatrix cm(holdout.labels);
    for (int i = 0; i < holdout.size(); ++i) {
        const auto idx = static_cast<std::size_t>(i);
        cm.add(holdout.y[idx], clf.classify(holdout.X[idx], 0.0f).index);
    }
    return cm;
}

class SymbolRecognizer {
public:
    struct Prediction {
        int index = -1;
        std::string label;
        float confidence = 0.0f;
        bool lowConfidence = true;
        bool usedFallback = false;
    };

    SymbolRecognizer() { heuristic_.fitCanonical(); }

    void setModel(const GlyphClassifier& model) {
        model_ = model;
        loaded_ = model_.numClasses() > 0;
    }

    bool loadModel(const std::string& blob) {
        GlyphClassifier next;
        if (!next.deserialize(blob)) {
            loaded_ = false;
            return false;
        }
        model_ = std::move(next);
        loaded_ = true;
        return true;
    }

    bool hasModel() const noexcept { return loaded_; }

    Prediction recognize(const cv::Mask& mask, int featSize = 12, float minConfidence = 0.5f) const {
        const auto features = normalizeGlyph(mask, featSize);
        if (loaded_) {
            const auto res = model_.classify(features, minConfidence);
            if (!res.lowConfidence) {
                return {res.index, res.label, res.confidence, false, false};
            }
        }
        const auto fb = heuristic_.classify(features, minConfidence);
        return {fb.index, fb.label, fb.confidence, fb.lowConfidence, true};
    }

private:
    GlyphClassifier model_;
    HeuristicClassifier heuristic_;
    bool loaded_ = false;
};

} // namespace IKore::ml
