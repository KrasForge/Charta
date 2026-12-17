#pragma once

#include <algorithm>
#include <any>
#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>

namespace IKore {

class Entity;

class EventData {
public:
    virtual ~EventData() = default;
    Entity* sender = nullptr;
};

template <typename T>
class TypedEventData : public EventData {
public:
    T data;
    TypedEventData(const T& value) : data(value) {}
};

using EventCallback = std::function<void(const std::shared_ptr<EventData>&)>;

struct EventSubscription {
    std::string eventType;
    std::size_t id = 0;

    bool operator==(const EventSubscription& rhs) const noexcept {
        return id == rhs.id && eventType == rhs.eventType;
    }
};

class EventSystem {
public:
    static EventSystem& getInstance() {
        static EventSystem bus;
        return bus;
    }

    EventSubscription subscribe(const std::string& eventType, EventCallback callback) {
        const std::size_t token = seq_++;
        channels_[eventType].push_back({token, std::move(callback)});
        return {eventType, token};
    }

    void unsubscribe(const EventSubscription& subscription) {
        const auto ch = channels_.find(subscription.eventType);
        if (ch == channels_.end()) return;
        auto& list = ch->second;
        list.erase(std::remove_if(list.begin(), list.end(),
                                  [&](const Slot& s) { return s.id == subscription.id; }),
                   list.end());
        if (list.empty()) channels_.erase(ch);
    }

    void publish(const std::string& eventType, const std::shared_ptr<EventData>& data) {
        const auto ch = channels_.find(eventType);
        if (ch == channels_.end()) return;
        const auto snapshot = ch->second;
        for (const auto& slot : snapshot) {
            if (slot.fn) slot.fn(data);
        }
    }

    template <typename T>
    void publish(const std::string& eventType, const T& data, Entity* sender = nullptr) {
        auto payload = std::make_shared<TypedEventData<T>>(data);
        payload->sender = sender;
        publish(eventType, std::static_pointer_cast<EventData>(payload));
    }

    void clear() {
        channels_.clear();
        seq_ = 0;
    }

private:
    struct Slot {
        std::size_t id = 0;
        EventCallback fn;
    };

    EventSystem() = default;
    ~EventSystem() = default;
    EventSystem(const EventSystem&) = delete;
    EventSystem& operator=(const EventSystem&) = delete;
    EventSystem(EventSystem&&) = delete;
    EventSystem& operator=(EventSystem&&) = delete;

    std::unordered_map<std::string, std::vector<Slot>> channels_;
    std::size_t seq_ = 0;
};

} // namespace IKore
