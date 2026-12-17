#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace IKore {

enum class PropertyType { Bool, Int, Float, Float3, String };

struct Vec3f {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct Property {
    std::string name;
    PropertyType type = PropertyType::Float;

    std::function<bool()> getBool;
    std::function<void(bool)> setBool;
    std::function<int()> getInt;
    std::function<void(int)> setInt;
    std::function<float()> getFloat;
    std::function<void(float)> setFloat;
    std::function<Vec3f()> getVec3;
    std::function<void(Vec3f)> setVec3;
    std::function<std::string()> getString;
    std::function<void(std::string)> setString;

    float minValue = 0.0f;
    float maxValue = 0.0f;
    float speed = 0.1f;
};

inline Property propBool(std::string name, std::function<bool()> getter, std::function<void(bool)> setter) {
    Property prop;
    prop.name = std::move(name);
    prop.type = PropertyType::Bool;
    prop.getBool = std::move(getter);
    prop.setBool = std::move(setter);
    return prop;
}

inline Property propInt(std::string name, std::function<int()> getter, std::function<void(int)> setter,
                        float speed = 1.0f, float minValue = 0.0f, float maxValue = 0.0f) {
    Property prop;
    prop.name = std::move(name);
    prop.type = PropertyType::Int;
    prop.getInt = std::move(getter);
    prop.setInt = std::move(setter);
    prop.minValue = minValue;
    prop.maxValue = maxValue;
    prop.speed = speed;
    return prop;
}

inline Property propFloat(std::string name, std::function<float()> getter, std::function<void(float)> setter,
                          float speed = 0.1f, float minValue = 0.0f, float maxValue = 0.0f) {
    Property prop;
    prop.name = std::move(name);
    prop.type = PropertyType::Float;
    prop.getFloat = std::move(getter);
    prop.setFloat = std::move(setter);
    prop.minValue = minValue;
    prop.maxValue = maxValue;
    prop.speed = speed;
    return prop;
}

inline Property propFloat3(std::string name, std::function<Vec3f()> getter, std::function<void(Vec3f)> setter,
                           float speed = 0.1f) {
    Property prop;
    prop.name = std::move(name);
    prop.type = PropertyType::Float3;
    prop.getVec3 = std::move(getter);
    prop.setVec3 = std::move(setter);
    prop.speed = speed;
    return prop;
}

inline Property propString(std::string name, std::function<std::string()> getter,
                           std::function<void(std::string)> setter) {
    Property prop;
    prop.name = std::move(name);
    prop.type = PropertyType::String;
    prop.getString = std::move(getter);
    prop.setString = std::move(setter);
    return prop;
}

struct ComponentView {
    std::string name;
    std::vector<Property> properties;
};

class EntityInspector {
public:
    using EntityId = std::uint64_t;
    static constexpr EntityId kNoEntity = ~EntityId{0};
    using Builder = std::function<std::vector<ComponentView>(EntityId)>;

    void setBuilder(Builder builder) {
        builder_ = std::move(builder);
        if (active_) populate();
    }

    void select(EntityId id) {
        if (active_ && id == target_) return;
        target_ = id;
        active_ = true;
        populate();
    }

    void deselect() {
        active_ = false;
        target_ = kNoEntity;
        cache_.clear();
    }

    void refresh() {
        if (active_) populate();
    }

    bool hasSelection() const noexcept { return active_; }
    EntityId selected() const noexcept { return target_; }
    const std::vector<ComponentView>& components() const noexcept { return cache_; }
    std::size_t rebuildCount() const noexcept { return builds_; }

private:
    void populate() {
        cache_ = (builder_ && active_) ? builder_(target_) : std::vector<ComponentView>{};
        ++builds_;
    }

    Builder builder_;
    std::vector<ComponentView> cache_;
    EntityId target_ = kNoEntity;
    bool active_ = false;
    std::size_t builds_ = 0;
};

} // namespace IKore
