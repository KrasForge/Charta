#pragma once

#include "core/ecs/components/Components.h"

#include <algorithm>
#include <cstddef>
#include <deque>
#include <string>
#include <vector>

namespace IKore::ai {

struct Percept {
    std::string type;
    std::string subject;
    float intensity = 1.0f;
    ecs::Vec3 position{};
};

// Bounded FIFO log of recent observation strings (newest at back).
class Memory {
public:
    explicit Memory(std::size_t capacity = 16) : cap_(capacity > 0 ? capacity : 1) {}

    void remember(const std::string& note) {
        entries_.push_back(note);
        while (entries_.size() > cap_) entries_.pop_front();
    }

    bool recalls(const std::string& substr) const {
        return std::any_of(entries_.begin(), entries_.end(),
                           [&](const std::string& item) { return item.find(substr) != std::string::npos; });
    }

    std::size_t size() const noexcept { return entries_.size(); }
    std::size_t capacity() const noexcept { return cap_; }
    void clear() { entries_.clear(); }
    const std::deque<std::string>& notes() const noexcept { return entries_; }

private:
    std::deque<std::string> entries_;
    std::size_t cap_;
};

struct BrainContext {
    std::string npcName;
    std::string goal;
    ecs::Vec3 selfPosition{};
    ecs::Vec3 goalPosition{};
    float arriveRadius = 0.5f;
    std::vector<Percept> percepts;
    const Memory* memory = nullptr;

    const Percept* perceived(const std::string& type) const {
        const auto it = std::find_if(percepts.begin(), percepts.end(),
                                     [&](const Percept& p) { return p.type == type; });
        return it == percepts.end() ? nullptr : &*it;
    }

    bool atGoal() const noexcept { return (goalPosition - selfPosition).length() <= arriveRadius; }
};

struct Decision {
    std::string action;
    std::string target;
    ecs::Vec3 position{};
    std::string rationale;
    bool valid = true;
};

class IBrain {
public:
    virtual ~IBrain() = default;
    virtual Decision think(const BrainContext& ctx) = 0;
    virtual const char* name() const = 0;
};

} // namespace IKore::ai
