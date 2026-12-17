#pragma once

#include "ai/Brain.h"

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace IKore::ai {

enum class Status { Success, Failure, Running };

struct BtState {
    const BrainContext& ctx;
    Decision& out;
};

using BtNode = std::function<Status(BtState&)>;

inline BtNode sequence(std::vector<BtNode> children) {
    return [nodes = std::move(children)](BtState& state) {
        for (const auto& node : nodes) {
            if (const Status res = node(state); res != Status::Success) return res;
        }
        return Status::Success;
    };
}

inline BtNode selector(std::vector<BtNode> children) {
    return [nodes = std::move(children)](BtState& state) {
        for (const auto& node : nodes) {
            if (const Status res = node(state); res != Status::Failure) return res;
        }
        return Status::Failure;
    };
}

inline BtNode condition(std::function<bool(const BrainContext&)> pred) {
    return [check = std::move(pred)](BtState& state) {
        return check(state.ctx) ? Status::Success : Status::Failure;
    };
}

inline BtNode action(std::function<void(const BrainContext&, Decision&)> effect) {
    return [run = std::move(effect)](BtState& state) {
        run(state.ctx, state.out);
        return Status::Success;
    };
}

inline BtNode inverter(BtNode child) {
    return [inner = std::move(child)](BtState& state) {
        switch (inner(state)) {
            case Status::Success: return Status::Failure;
            case Status::Failure: return Status::Success;
            case Status::Running: return Status::Running;
        }
        return Status::Failure;
    };
}

class BehaviorTreeBrain : public IBrain {
public:
    explicit BehaviorTreeBrain(BtNode root, Decision fallback = makeIdle())
        : root_(std::move(root)), fallback_(std::move(fallback)) {}

    Decision think(const BrainContext& ctx) override {
        Decision result = fallback_;
        BtState state{ctx, result};
        if (root_) root_(state);
        result.valid = true;
        return result;
    }

    const char* name() const override { return "BehaviorTreeBrain"; }

    static Decision makeIdle() { return {"idle", {}, {}, "nothing to do", true}; }

private:
    BtNode root_;
    Decision fallback_;
};

// Default offline brain: flee perceived threats (5 units away), else move toward goal, else idle.
inline std::unique_ptr<IBrain> makeDefaultNpcBrain() {
    auto fleeThreat = sequence({
        condition([](const BrainContext& ctx) { return ctx.perceived("threat") != nullptr; }),
        action([](const BrainContext& ctx, Decision& out) {
            const Percept* threat = ctx.perceived("threat");
            const ecs::Vec3 away = (ctx.selfPosition - threat->position).normalized();
            out.action = "flee";
            out.target = threat->subject;
            out.position = ctx.selfPosition + away * 5.0f;
            out.rationale = "fleeing " + threat->subject;
        }),
    });

    auto moveToGoal = sequence({
        condition([](const BrainContext& ctx) { return !ctx.goal.empty() && !ctx.atGoal(); }),
        action([](const BrainContext& ctx, Decision& out) {
            out.action = "move_to";
            out.target = ctx.goal;
            out.position = ctx.goalPosition;
            out.rationale = "pursuing goal " + ctx.goal;
        }),
    });

    auto restIdle = action([](const BrainContext&, Decision& out) {
        out.action = "idle";
        out.rationale = "at goal / nothing to react to";
    });

    return std::make_unique<BehaviorTreeBrain>(
        selector({std::move(fleeThreat), std::move(moveToGoal), std::move(restIdle)}));
}

} // namespace IKore::ai
