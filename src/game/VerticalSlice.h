#pragma once

#include "core/ecs/ECS.h"
#include "core/ecs/components/Components.h"
#include "core/sim/Crowd.h"
#include "core/sim/Simulation.h"
#include "core/sim/Timeline.h"
#include "world/GeoJsonImporter.h"
#include "world/NavMesh.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace IKore::game {

struct AgentSnapshot {
    ecs::Vec3 position{};
    bool arrived = false;
};

using CrowdState = std::vector<AgentSnapshot>;

class VerticalSlice {
public:
    struct Config {
        float cellSize = 1.0f;
        float agentRadius = 0.3f;
        float boundsMargin = 4.0f;
        float agentSpeed = 4.0f;
        double fixedDelta = 1.0 / 60.0;
        int maxStepsPerFrame = 8;
        std::size_t historyCapacity = 600;
        std::uint64_t seed = 1;
    };

    VerticalSlice() : VerticalSlice(Config{}) {}

    explicit VerticalSlice(Config cfg)
        : cfg_(cfg),
          timeline_(CrowdState{}, cfg.seed, cfg.fixedDelta, cfg.historyCapacity, cfg.maxStepsPerFrame) {}

    bool loadFromGeoJson(const std::string& geojson, const world::GeoImportOptions& options = {}) {
        city_ = world::importString(geojson, options);
        return rebuildGrid();
    }

    bool buildFrom(const world::City& city) {
        city_ = city;
        return rebuildGrid();
    }

    void setGoal(const ecs::Vec3& target) {
        goal_ = target;
        field_ = sim::buildFlowField(grid_, target);
        hasGoal_ = true;
    }

    std::size_t spawnCrowd(int count) {
        std::vector<ecs::Vec3> candidates;
        const int goalX = grid_.cellX(goal_.x);
        const int goalZ = grid_.cellZ(goal_.z);
        for (int cz = 0; cz < grid_.height; ++cz) {
            for (int cx = 0; cx < grid_.width; ++cx) {
                if (!grid_.isWalkable(cx, cz)) continue;
                if (hasGoal_ && std::abs(cx - goalX) <= 1 && std::abs(cz - goalZ) <= 1) continue;
                candidates.push_back(grid_.cellCenter(cx, cz));
            }
        }
        if (candidates.empty() || count <= 0) return 0;

        sim::DeterministicRng rng(cfg_.seed);
        const int upper = static_cast<int>(candidates.size());
        for (int i = 0; i < count; ++i) {
            // Preserve inclusive upper=size() modulus for deterministic spawn parity; clamp to valid index.
            auto pick = static_cast<std::size_t>(rng.nextInt(0, upper));
            if (pick >= candidates.size()) pick = candidates.size() - 1;
            agents_.push_back(sim::spawnAgent(reg_, candidates[pick], cfg_.agentSpeed));
        }
        snapshot(initial_);
        return agents_.size();
    }

    int step() { return advance(cfg_.fixedDelta); }

    int advance(double realSeconds) {
        if (!hasGoal_) return 0;
        timeline_.advance(realSeconds, [this](CrowdState& state, std::uint64_t, sim::DeterministicRng&) {
            moving_ = sim::steerCrowd(reg_, grid_, field_, static_cast<float>(cfg_.fixedDelta));
            snapshot(state);
        });
        return moving_;
    }

    bool rewindTo(std::uint64_t targetTick) {
        if (!timeline_.rewindTo(targetTick)) return false;
        applySnapshot(timeline_.state());
        return true;
    }

    void resetCrowd() { applySnapshot(initial_); }

    const world::City& city() const noexcept { return city_; }
    const world::NavGrid& grid() const noexcept { return grid_; }
    const sim::FlowField& field() const noexcept { return field_; }
    ecs::Registry& registry() noexcept { return reg_; }
    ecs::Vec3 goal() const noexcept { return goal_; }
    bool hasGoal() const noexcept { return hasGoal_; }

    std::uint64_t tick() const noexcept { return timeline_.tick(); }
    std::uint64_t oldestTick() const noexcept { return timeline_.oldestTick(); }
    std::size_t agentCount() const noexcept { return agents_.size(); }
    int agentsMoving() const noexcept { return moving_; }

    ecs::Vec3 agentPosition(std::size_t idx) const {
        return reg_.get<ecs::Transform>(agents_[idx]).position;
    }

    bool agentArrived(std::size_t idx) const { return reg_.get<sim::CrowdAgent>(agents_[idx]).arrived; }

    std::size_t arrivedCount() const {
        std::size_t n = 0;
        for (std::size_t i = 0; i < agents_.size(); ++i) {
            if (agentArrived(i)) ++n;
        }
        return n;
    }

private:
    void snapshot(CrowdState& dst) const {
        dst.resize(agents_.size());
        for (std::size_t i = 0; i < agents_.size(); ++i) {
            dst[i] = {reg_.get<ecs::Transform>(agents_[i]).position,
                      reg_.get<sim::CrowdAgent>(agents_[i]).arrived};
        }
    }

    void applySnapshot(const CrowdState& src) {
        const std::size_t n = std::min(src.size(), agents_.size());
        for (std::size_t i = 0; i < n; ++i) {
            reg_.get<ecs::Transform>(agents_[i]).position = src[i].position;
            reg_.get<sim::CrowdAgent>(agents_[i]).arrived = src[i].arrived;
        }
    }

    bool rebuildGrid() {
        bool hasPts = false;
        float loX = 0.0f, loZ = 0.0f, hiX = 0.0f, hiZ = 0.0f;
        const auto include = [&](const ecs::Vec3& p) {
            if (!hasPts) {
                loX = hiX = p.x;
                loZ = hiZ = p.z;
                hasPts = true;
            } else {
                loX = std::min(loX, p.x);
                hiX = std::max(hiX, p.x);
                loZ = std::min(loZ, p.z);
                hiZ = std::max(hiZ, p.z);
            }
        };
        for (const auto& b : city_.buildings) {
            for (const auto& p : b.footprint) include(p);
        }
        for (const auto& r : city_.roads) {
            for (const auto& p : r.centerline) include(p);
        }
        for (const auto& reg : city_.regions) {
            for (const auto& p : reg.footprint) include(p);
        }
        if (!hasPts) return false;

        std::vector<world::Obstacle> obs;
        obs.reserve(city_.buildings.size());
        for (const auto& b : city_.buildings) obs.push_back(world::Obstacle{b.center, b.size, 0.0f});
        grid_ = world::bake(loX - cfg_.boundsMargin, loZ - cfg_.boundsMargin, hiX + cfg_.boundsMargin,
                            hiZ + cfg_.boundsMargin, cfg_.cellSize, obs, cfg_.agentRadius);
        return grid_.walkableCount() > 0;
    }

    Config cfg_;
    world::City city_;
    world::NavGrid grid_;
    sim::FlowField field_;
    ecs::Registry reg_;
    std::vector<ecs::Entity> agents_;
    sim::Timeline<CrowdState> timeline_;
    CrowdState initial_;
    ecs::Vec3 goal_{};
    bool hasGoal_ = false;
    int moving_ = 0;
};

} // namespace IKore::game
