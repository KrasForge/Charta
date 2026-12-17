#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace IKore::render {

class RenderPassGraph {
public:
    void addPass(const std::string& name, std::vector<std::string> dependencies = {}) {
        if (lookup_.find(name) != lookup_.end()) return;
        lookup_.emplace(name, nodes_.size());
        nodes_.push_back(Node{name, std::move(dependencies)});
    }

    bool hasPass(const std::string& name) const { return lookup_.find(name) != lookup_.end(); }
    std::size_t passCount() const noexcept { return nodes_.size(); }

    bool dependenciesResolved() const {
        for (const auto& node : nodes_) {
            for (const auto& dep : node.deps) {
                if (lookup_.find(dep) == lookup_.end()) return false;
            }
        }
        return true;
    }

    // Sweeps in insertion order; unregistered dependencies impose no constraint. Empty on cycle.
    std::vector<std::string> order() const {
        const std::size_t n = nodes_.size();
        std::vector<std::uint8_t> emitted(n, 0);
        std::vector<std::string> seq;
        seq.reserve(n);

        auto depsSatisfied = [&](const Node& node) {
            for (const auto& dep : node.deps) {
                const auto it = lookup_.find(dep);
                if (it != lookup_.end() && !emitted[it->second]) return false;
            }
            return true;
        };

        while (seq.size() < n) {
            const std::size_t before = seq.size();
            for (std::size_t idx = 0; idx < n; ++idx) {
                if (!emitted[idx] && depsSatisfied(nodes_[idx])) {
                    emitted[idx] = 1;
                    seq.push_back(nodes_[idx].name);
                }
            }
            if (seq.size() == before) return {};
        }
        return seq;
    }

    bool hasCycle() const { return !nodes_.empty() && order().empty(); }

    void clear() noexcept {
        nodes_.clear();
        lookup_.clear();
    }

private:
    struct Node {
        std::string name;
        std::vector<std::string> deps;
    };

    std::vector<Node> nodes_;
    std::unordered_map<std::string, std::size_t> lookup_;
};

} // namespace IKore::render
