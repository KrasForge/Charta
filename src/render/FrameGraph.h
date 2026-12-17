#pragma once

#include "render/RenderPassGraph.h"

#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace IKore::render {

namespace passes {
inline constexpr const char* Shadow = "shadow";
inline constexpr const char* SceneBegin = "scene_begin";
inline constexpr const char* Skybox = "skybox";
inline constexpr const char* Forward = "forward";
inline constexpr const char* Particles = "particles";
inline constexpr const char* PostProcess = "postprocess";
} // namespace passes

inline RenderPassGraph buildDefaultFrameGraph() {
    RenderPassGraph g;
    g.addPass(passes::Shadow);
    g.addPass(passes::SceneBegin);
    g.addPass(passes::Skybox, {passes::SceneBegin});
    g.addPass(passes::Forward, {passes::Shadow, passes::SceneBegin, passes::Skybox});
    g.addPass(passes::Particles, {passes::Forward});
    g.addPass(passes::PostProcess, {passes::Particles});
    return g;
}

class FrameGraphExecutor {
public:
    using Handler = std::function<void()>;

    explicit FrameGraphExecutor(RenderPassGraph graph)
        : graph_(std::move(graph)), schedule_(graph_.order()) {}

    void setHandler(const std::string& pass, Handler handler) {
        callbacks_[pass] = std::move(handler);
    }

    void execute() const {
        for (const auto& name : schedule_) {
            const auto it = callbacks_.find(name);
            if (it != callbacks_.end() && it->second) it->second();
        }
    }

    const RenderPassGraph& graph() const noexcept { return graph_; }
    const std::vector<std::string>& order() const noexcept { return schedule_; }

private:
    RenderPassGraph graph_;
    std::vector<std::string> schedule_;
    std::unordered_map<std::string, Handler> callbacks_;
};

} // namespace IKore::render
