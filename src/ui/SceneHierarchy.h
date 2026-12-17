#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace IKore {

class SceneHierarchy {
public:
    using NodeId = std::uint64_t;
    static constexpr NodeId kNoNode = ~NodeId{0};

    bool add(NodeId id, std::string label, NodeId parentId = kNoNode) {
        if (id == kNoNode || exists(id)) return false;
        if (parentId != kNoNode && !exists(parentId)) return false;
        records_.emplace(id, Record{std::move(label), parentId, {}});
        siblingsOf(parentId).push_back(id);
        return true;
    }

    bool exists(NodeId id) const { return records_.find(id) != records_.end(); }
    std::size_t size() const noexcept { return records_.size(); }

    void clear() {
        records_.clear();
        topLevel_.clear();
    }

    bool remove(NodeId id, bool recursive = true) {
        const auto it = records_.find(id);
        if (it == records_.end()) return false;
        const NodeId par = it->second.parent;

        if (recursive) {
            for (NodeId member : subtree(id)) records_.erase(member);
        } else {
            const auto kids = it->second.kids;
            for (NodeId kid : kids) {
                records_[kid].parent = par;
                siblingsOf(par).push_back(kid);
            }
            records_.erase(id);
        }
        unlinkChild(par, id);
        return true;
    }

    bool rename(NodeId id, std::string label) {
        const auto it = records_.find(id);
        if (it == records_.end()) return false;
        it->second.label = std::move(label);
        return true;
    }

    const std::string& name(NodeId id) const {
        static const std::string kEmpty;
        const auto it = records_.find(id);
        return it == records_.end() ? kEmpty : it->second.label;
    }

    bool reparent(NodeId id, NodeId nextParent) {
        const auto it = records_.find(id);
        if (it == records_.end()) return false;
        if (nextParent != kNoNode && !exists(nextParent)) return false;
        if (nextParent == id || isAncestor(id, nextParent)) return false;

        const NodeId prevParent = it->second.parent;
        if (prevParent == nextParent) return true;
        unlinkChild(prevParent, id);
        it->second.parent = nextParent;
        siblingsOf(nextParent).push_back(id);
        return true;
    }

    NodeId parent(NodeId id) const {
        const auto it = records_.find(id);
        return it == records_.end() ? kNoNode : it->second.parent;
    }

    const std::vector<NodeId>& children(NodeId id) const {
        if (id == kNoNode) return topLevel_;
        static const std::vector<NodeId> kEmpty;
        const auto it = records_.find(id);
        return it == records_.end() ? kEmpty : it->second.kids;
    }

    const std::vector<NodeId>& roots() const noexcept { return topLevel_; }

    bool isAncestor(NodeId ancestor, NodeId node) const {
        for (NodeId cur = parent(node); cur != kNoNode; cur = parent(cur)) {
            if (cur == ancestor) return true;
        }
        return false;
    }

    std::vector<NodeId> subtree(NodeId root) const {
        std::vector<NodeId> members;
        if (!exists(root)) return members;
        std::vector<NodeId> pending{root};
        while (!pending.empty()) {
            const NodeId cur = pending.back();
            pending.pop_back();
            members.push_back(cur);
            if (const auto it = records_.find(cur); it != records_.end()) {
                for (NodeId k : it->second.kids) pending.push_back(k);
            }
        }
        return members;
    }

    std::vector<std::pair<NodeId, int>> flatten() const {
        std::vector<std::pair<NodeId, int>> rows;
        for (NodeId r : topLevel_) walkPreorder(r, 0, rows);
        return rows;
    }

private:
    struct Record {
        std::string label;
        NodeId parent = kNoNode;
        std::vector<NodeId> kids;
    };

    std::vector<NodeId>& siblingsOf(NodeId par) {
        return par == kNoNode ? topLevel_ : records_[par].kids;
    }

    void unlinkChild(NodeId par, NodeId kid) {
        auto& list = siblingsOf(par);
        list.erase(std::remove(list.begin(), list.end(), kid), list.end());
    }

    void walkPreorder(NodeId id, int depth, std::vector<std::pair<NodeId, int>>& out) const {
        out.emplace_back(id, depth);
        if (const auto it = records_.find(id); it != records_.end()) {
            for (NodeId k : it->second.kids) walkPreorder(k, depth + 1, out);
        }
    }

    std::unordered_map<NodeId, Record> records_;
    std::vector<NodeId> topLevel_;
};

} // namespace IKore
