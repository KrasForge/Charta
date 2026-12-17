#pragma once

#include "ai/LlmBrain.h"
#include "core/ecs/Registry.h"
#include "core/ecs/components/Components.h"
#include "world/SvgFloorPlanImporter.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace IKore::ai {

struct ObjectSpec {
    std::string kind;
    int count = 1;
};

struct SceneRequest {
    std::string layout = "cluster";
    std::vector<ObjectSpec> objects;
    bool understood = false;

    int countOf(const std::string& kind) const {
        const auto it = std::find_if(objects.begin(), objects.end(),
                                     [&](const ObjectSpec& o) { return o.kind == kind; });
        return it == objects.end() ? 0 : it->count;
    }
    bool has(const std::string& kind) const { return countOf(kind) > 0; }
};

struct Placement {
    std::string kind;
    world::Box box;
};

struct AuthoredScene {
    SceneRequest request;
    std::vector<Placement> placements;
    world::FloorPlan plan;
    std::size_t entitiesCreated = 0;
};

namespace detail {

constexpr float kScenePi = 3.14159265f;

// Footprint (X, Z) and height (Y) in world units for each known prop kind.
inline ecs::Vec3 propDimensions(const std::string& kind) {
    struct Dim {
        const char* name;
        ecs::Vec3 size;
    };
    static constexpr Dim kDims[] = {
        {"stall", {1.5f, 2.0f, 1.5f}},   {"fountain", {2.0f, 1.0f, 2.0f}},
        {"tree", {1.0f, 4.0f, 1.0f}},    {"bench", {1.5f, 0.5f, 0.6f}},
        {"lamp", {0.3f, 3.0f, 0.3f}},    {"statue", {1.0f, 2.5f, 1.0f}},
        {"tower", {3.0f, 8.0f, 3.0f}},   {"house", {4.0f, 3.0f, 4.0f}},
    };
    for (const auto& entry : kDims) {
        if (kind == entry.name) return entry.size;
    }
    return {1.0f, 1.0f, 1.0f};
}

inline std::vector<std::string> splitAlphaNumLower(const std::string& text) {
    std::vector<std::string> out;
    std::string word;
    for (char ch : text) {
        const auto uch = static_cast<unsigned char>(ch);
        if (std::isalnum(uch)) {
            word += static_cast<char>(std::tolower(uch));
        } else if (!word.empty()) {
            out.push_back(std::move(word));
            word.clear();
        }
    }
    if (!word.empty()) out.push_back(std::move(word));
    return out;
}

inline std::string resolveKind(const std::string& token) {
    struct Alias {
        const char* word;
        const char* kind;
    };
    static constexpr Alias kAliases[] = {
        {"stall", "stall"},       {"stalls", "stall"},       {"fountain", "fountain"},
        {"fountains", "fountain"},{"tree", "tree"},          {"trees", "tree"},
        {"bench", "bench"},       {"benches", "bench"},      {"lamp", "lamp"},
        {"lamps", "lamp"},        {"lamppost", "lamp"},      {"lampposts", "lamp"},
        {"statue", "statue"},     {"statues", "statue"},     {"tower", "tower"},
        {"towers", "tower"},      {"house", "house"},        {"houses", "house"},
    };
    for (const auto& a : kAliases) {
        if (token == a.word) return a.kind;
    }
    return {};
}

inline bool isPlazaToken(const std::string& token) {
    return token == "square" || token == "plaza" || token == "market";
}

inline int parseCountToken(const std::string& token) {
    struct WordNum {
        const char* word;
        int val;
    };
    static constexpr WordNum kWords[] = {
        {"a", 1},      {"an", 1},     {"one", 1},    {"two", 2},   {"three", 3},
        {"four", 4},   {"five", 5},   {"six", 6},    {"seven", 7}, {"eight", 8},
        {"nine", 9},   {"ten", 10},   {"eleven", 11},{"twelve", 12},
    };
    for (const auto& w : kWords) {
        if (token == w.word) return w.val;
    }
    if (!token.empty() && std::isdigit(static_cast<unsigned char>(token[0]))) {
        return static_cast<int>(std::strtol(token.c_str(), nullptr, 10));
    }
    return -1;
}

} // namespace detail

inline float stallRingRadius(int stallCount) {
    const float needed = stallCount > 0 ? (stallCount * (1.5f * 1.6f)) / (2.0f * detail::kScenePi) : 0.0f;
    return std::max(needed, 4.0f);
}

inline SceneRequest interpretPrompt(const std::string& prompt) {
    const auto words = detail::splitAlphaNumLower(prompt);
    SceneRequest req;
    for (std::size_t i = 0; i < words.size(); ++i) {
        if (detail::isPlazaToken(words[i])) req.layout = "square";
        const std::string kind = detail::resolveKind(words[i]);
        if (kind.empty() || req.has(kind)) continue;
        int qty = 1;
        if (i > 0) {
            if (const int parsed = detail::parseCountToken(words[i - 1]); parsed >= 0) qty = parsed;
        }
        if (qty > 0) req.objects.push_back({kind, qty});
    }
    req.understood = (req.layout == "square" || !req.objects.empty());
    return req;
}

inline SceneRequest interpretPromptLlm(const std::string& prompt, const CompletionFn& complete) {
    SceneRequest req;
    if (!complete) return req;

    const std::string ask =
        "Convert the scene request into a compact list of 'key=value;' pairs. Use "
        "layout=square for a plaza or market. Other keys are object kinds (stall, "
        "fountain, tree, bench, lamp, statue, tower, house) with integer counts. "
        "Reply with only the pairs. Request: " +
        prompt;

    detail::forEachKvPair(complete(ask), [&](const std::string& key, const std::string& val) {
        if (key == "layout") {
            if (detail::isPlazaToken(val)) req.layout = "square";
        } else if (const std::string kind = detail::resolveKind(key); !kind.empty() && !req.has(kind)) {
            const int qty = static_cast<int>(std::strtol(val.c_str(), nullptr, 10));
            if (qty > 0) req.objects.push_back({kind, qty});
        }
    });
    req.understood = (req.layout == "square" || !req.objects.empty());
    return req;
}

inline AuthoredScene layoutScene(const SceneRequest& req, const ecs::Vec3& anchor = ecs::Vec3{}) {
    constexpr float kTwoPi = 2.0f * detail::kScenePi;
    constexpr float kGroundH = 0.1f;

    AuthoredScene scene;
    scene.request = req;

    const int stalls = req.countOf("stall");
    const float ringR = stallRingRadius(stalls);
    const float halfExtent = ringR + 2.0f;

    auto placeOnGround = [&](const std::string& kind, float x, float z, float yaw) {
        const ecs::Vec3 dim = detail::propDimensions(kind);
        world::Box b{{x, dim.y * 0.5f, z}, dim, yaw};
        scene.placements.push_back({kind, b});
    };

    if (req.layout == "square") {
        world::Box slab{{anchor.x, -kGroundH * 0.5f, anchor.z},
                        {2.0f * halfExtent, kGroundH, 2.0f * halfExtent},
                        0.0f};
        scene.placements.push_back({"square", slab});
    }

    const int fountains = req.countOf("fountain");
    for (int f = 0; f < fountains; ++f) {
        const float r = fountains > 1 ? 1.5f : 0.0f;
        const float a = fountains > 1 ? (kTwoPi * f) / fountains : 0.0f;
        placeOnGround("fountain", anchor.x + std::cos(a) * r, anchor.z + std::sin(a) * r, 0.0f);
    }

    for (int s = 0; s < stalls; ++s) {
        const float a = (kTwoPi * s) / stalls;
        placeOnGround("stall", anchor.x + std::cos(a) * ringR, anchor.z + std::sin(a) * ringR,
                      a + detail::kScenePi);
    }

    std::vector<std::string> outerProps;
    for (const auto& spec : req.objects) {
        if (spec.kind == "stall" || spec.kind == "fountain") continue;
        for (int k = 0; k < spec.count; ++k) outerProps.push_back(spec.kind);
    }
    const float outerR = halfExtent - 0.75f;
    for (std::size_t j = 0; j < outerProps.size(); ++j) {
        const float a = (kTwoPi * j) / outerProps.size();
        placeOnGround(outerProps[j], anchor.x + std::cos(a) * outerR, anchor.z + std::sin(a) * outerR,
                      a + detail::kScenePi);
    }

    for (const auto& p : scene.placements) {
        if (p.kind == "square") {
            scene.plan.floor = p.box;
            scene.plan.hasFloor = true;
        } else {
            scene.plan.walls.push_back(p.box);
        }
    }
    return scene;
}

inline AuthoredScene authorScene(const std::string& prompt, ecs::Registry& registry,
                                 const ecs::Vec3& anchor = ecs::Vec3{}) {
    AuthoredScene scene = layoutScene(interpretPrompt(prompt), anchor);
    scene.entitiesCreated = world::emitToRegistry(scene.plan, registry);
    return scene;
}

inline AuthoredScene authorScene(const std::string& prompt, ecs::Registry& registry,
                                 const CompletionFn& complete,
                                 const ecs::Vec3& anchor = ecs::Vec3{}) {
    SceneRequest req = interpretPromptLlm(prompt, complete);
    if (!req.understood) req = interpretPrompt(prompt);
    AuthoredScene scene = layoutScene(req, anchor);
    scene.entitiesCreated = world::emitToRegistry(scene.plan, registry);
    return scene;
}

} // namespace IKore::ai
