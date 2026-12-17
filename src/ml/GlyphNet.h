#pragma once

#include "core/sim/Simulation.h"
#include "cv/Vectorize.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <numeric>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace IKore::ml {

inline std::vector<float> normalizeGlyph(const cv::Mask& mask, int size = 12) {
    if (size <= 0) return {};
    const std::size_t cells = static_cast<std::size_t>(size) * static_cast<std::size_t>(size);
    std::vector<float> grid(cells, 0.0f);

    int loX = mask.width, loY = mask.height, hiX = -1, hiY = -1;
    for (int y = 0; y < mask.height; ++y) {
        for (int x = 0; x < mask.width; ++x) {
            if (!mask.get(x, y)) continue;
            loX = std::min(loX, x);
            loY = std::min(loY, y);
            hiX = std::max(hiX, x);
            hiY = std::max(hiY, y);
        }
    }
    if (hiX < 0) return grid;

    const float spanW = static_cast<float>(hiX - loX + 1);
    const float spanH = static_cast<float>(hiY - loY + 1);
    std::vector<int> hits(cells, 0);

    for (int y = loY; y <= hiY; ++y) {
        const int gy = std::min(size - 1, static_cast<int>((y - loY) * size / spanH));
        for (int x = loX; x <= hiX; ++x) {
            const int gx = std::min(size - 1, static_cast<int>((x - loX) * size / spanW));
            const std::size_t slot = static_cast<std::size_t>(gy) * static_cast<std::size_t>(size) + gx;
            ++hits[slot];
            if (mask.get(x, y)) grid[slot] += 1.0f;
        }
    }
    for (std::size_t i = 0; i < cells; ++i) {
        if (hits[i] > 0) grid[i] /= static_cast<float>(hits[i]);
    }
    return grid;
}

class GlyphClassifier {
public:
    struct Result {
        std::string label;
        int index = -1;
        float confidence = 0.0f;
        bool lowConfidence = true;
    };

    void train(const std::vector<std::vector<float>>& X, const std::vector<int>& y,
               const std::vector<std::string>& labels, int epochs = 300, float lr = 0.5f,
               std::uint64_t seed = 1) {
        labels_ = labels;
        classes_ = static_cast<int>(labels.size());
        dims_ = X.empty() ? 0 : static_cast<int>(X.front().size());

        sim::DeterministicRng rng(seed);
        weights_.assign(static_cast<std::size_t>(classes_) * static_cast<std::size_t>(dims_), 0.0f);
        biases_.assign(static_cast<std::size_t>(classes_), 0.0f);
        for (float& w : weights_) w = (rng.nextFloat() - 0.5f) * 0.01f;

        const std::size_t count = std::min(X.size(), y.size());
        std::vector<std::size_t> perm(count);
        std::iota(perm.begin(), perm.end(), std::size_t{0});

        for (int ep = 0; ep < epochs; ++ep) {
            for (std::size_t i = count; i > 1; --i) {
                const auto pick = static_cast<std::size_t>(rng.nextInt(0, static_cast<int>(i - 1)));
                std::swap(perm[i - 1], perm[pick]);
            }
            for (std::size_t idx : perm) {
                const auto& feat = X[idx];
                const int target = y[idx];
                const auto probs = forward(feat);
                const int usable = std::min(dims_, static_cast<int>(feat.size()));
                for (int c = 0; c < classes_; ++c) {
                    const float err = probs[static_cast<std::size_t>(c)] - (c == target ? 1.0f : 0.0f);
                    const float step = lr * err;
                    biases_[static_cast<std::size_t>(c)] -= step;
                    float* row = weights_.data() + static_cast<std::size_t>(c) * dims_;
                    for (int d = 0; d < usable; ++d) row[d] -= step * feat[static_cast<std::size_t>(d)];
                }
            }
        }
    }

    std::vector<float> predictProba(const std::vector<float>& features) const { return forward(features); }

    Result classify(const std::vector<float>& features, float minConfidence = 0.5f) const {
        if (classes_ <= 0) return {};
        const auto probs = forward(features);
        const auto it = std::max_element(probs.begin(), probs.end());
        const int best = static_cast<int>(std::distance(probs.begin(), it));
        const float conf = *it;
        return {labels_[static_cast<std::size_t>(best)], best, conf, conf < minConfidence};
    }

    Result classifyGlyph(const cv::Mask& mask, int size = 12, float minConfidence = 0.5f) const {
        return classify(normalizeGlyph(mask, size), minConfidence);
    }

    int numClasses() const noexcept { return classes_; }
    int featureDim() const noexcept { return dims_; }
    const std::vector<std::string>& labels() const noexcept { return labels_; }

    std::string serialize() const {
        std::ostringstream out;
        out << "GLYPHNET1\n" << classes_ << ' ' << dims_ << '\n';
        for (const auto& name : labels_) out << name << '\n';
        out << std::scientific << std::setprecision(9);
        for (float b : biases_) out << b << '\n';
        for (float w : weights_) out << w << '\n';
        return out.str();
    }

    bool deserialize(const std::string& blob) {
        std::istringstream in(blob);
        std::string tag;
        int k = 0;
        int d = 0;
        if (!(in >> tag) || tag != "GLYPHNET1" || !(in >> k >> d) || k <= 0 || d <= 0) return false;

        std::vector<std::string> nextLabels(static_cast<std::size_t>(k));
        for (auto& s : nextLabels) {
            if (!(in >> s)) return false;
        }
        std::vector<float> nextBiases(static_cast<std::size_t>(k), 0.0f);
        for (float& b : nextBiases) {
            if (!(in >> b)) return false;
        }
        std::vector<float> nextWeights(static_cast<std::size_t>(k) * static_cast<std::size_t>(d), 0.0f);
        for (float& w : nextWeights) {
            if (!(in >> w)) return false;
        }

        classes_ = k;
        dims_ = d;
        labels_ = std::move(nextLabels);
        biases_ = std::move(nextBiases);
        weights_ = std::move(nextWeights);
        return true;
    }

private:
    std::vector<float> forward(const std::vector<float>& features) const {
        std::vector<float> scores(static_cast<std::size_t>(classes_), 0.0f);
        if (classes_ <= 0) return scores;
        const int usable = std::min(dims_, static_cast<int>(features.size()));
        float peak = -1e30f;
        for (int c = 0; c < classes_; ++c) {
            float acc = biases_[static_cast<std::size_t>(c)];
            const float* row = weights_.data() + static_cast<std::size_t>(c) * dims_;
            for (int d = 0; d < usable; ++d) acc += row[d] * features[static_cast<std::size_t>(d)];
            scores[static_cast<std::size_t>(c)] = acc;
            peak = std::max(peak, acc);
        }
        float norm = 0.0f;
        for (float& v : scores) {
            v = std::exp(v - peak);
            norm += v;
        }
        if (norm > 0.0f) {
            for (float& v : scores) v /= norm;
        }
        return scores;
    }

    std::vector<std::string> labels_;
    std::vector<float> weights_;
    std::vector<float> biases_;
    int classes_ = 0;
    int dims_ = 0;
};

} // namespace IKore::ml
