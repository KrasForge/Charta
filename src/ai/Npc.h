#pragma once

#include "ai/Brain.h"
#include "core/EventSystem.h"

#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace IKore::ai {

class Npc {
public:
    Npc(std::string name, std::unique_ptr<IBrain> brain, std::size_t memoryCapacity = 16)
        : name_(std::move(name)), brain_(std::move(brain)), memory_(memoryCapacity) {}

    void setGoal(std::string goal, const ecs::Vec3& goalPosition) {
        goal_ = std::move(goal);
        goalPos_ = goalPosition;
    }
    void setPosition(const ecs::Vec3& position) { pos_ = position; }
    void setArriveRadius(float radius) { arriveRadius_ = radius; }
    void setBrain(std::unique_ptr<IBrain> brain) { brain_ = std::move(brain); }
    IBrain* brain() { return brain_.get(); }

    void perceive(const Percept& p) {
        percepts_.push_back(p);
        memory_.remember(p.type + ":" + p.subject);
    }

    Decision decide() {
        BrainContext ctx{name_, goal_, pos_, goalPos_, arriveRadius_, percepts_, &memory_};
        Decision chosen = brain_ ? brain_->think(ctx) : Decision{};
        percepts_.clear();
        return chosen;
    }

    const std::string& name() const noexcept { return name_; }
    const std::string& goal() const noexcept { return goal_; }
    Memory& memory() noexcept { return memory_; }
    const Memory& memory() const noexcept { return memory_; }
    const ecs::Vec3& position() const noexcept { return pos_; }
    std::size_t pendingPercepts() const noexcept { return percepts_.size(); }

private:
    std::string name_;
    std::unique_ptr<IBrain> brain_;
    Memory memory_;
    std::string goal_;
    ecs::Vec3 pos_{};
    ecs::Vec3 goalPos_{};
    float arriveRadius_ = 0.5f;
    std::vector<Percept> percepts_;
};

class NpcEventBridge {
public:
    explicit NpcEventBridge(Npc& npc, EventSystem& events = EventSystem::getInstance(),
                            std::string actionEventType = "npc.action")
        : npc_(npc), events_(events), actionEventType_(std::move(actionEventType)) {}

    ~NpcEventBridge() {
        for (const auto& sub : subs_) events_.unsubscribe(sub);
    }

    NpcEventBridge(const NpcEventBridge&) = delete;
    NpcEventBridge& operator=(const NpcEventBridge&) = delete;

    void listen(const std::string& eventType) {
        subs_.push_back(events_.subscribe(
            eventType, [this, eventType](const std::shared_ptr<EventData>& payload) {
                Percept p;
                if (const auto* typed = dynamic_cast<const TypedEventData<Percept>*>(payload.get())) {
                    p = typed->data;
                }
                if (p.type.empty()) p.type = eventType;
                npc_.perceive(p);
            }));
    }

    Decision step() {
        Decision chosen = npc_.decide();
        events_.publish<Decision>(actionEventType_, chosen);
        return chosen;
    }

private:
    Npc& npc_;
    EventSystem& events_;
    std::string actionEventType_;
    std::vector<EventSubscription> subs_;
};

} // namespace IKore::ai
