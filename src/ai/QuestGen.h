#pragma once

#include "ai/Brain.h"
#include "ai/LlmBrain.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace IKore::ai {

struct WorldState {
    std::vector<std::string> locations;
    std::vector<std::string> entities;
    std::vector<std::string> events;

    static bool contains(const std::vector<std::string>& items, const std::string& target) {
        return std::find(items.begin(), items.end(), target) != items.end();
    }
    bool hasLocation(const std::string& loc) const { return contains(locations, loc); }
    bool hasEntity(const std::string& ent) const { return contains(entities, ent); }
};

struct QuestContext {
    std::string npcName;
    std::string goal;
    const Memory* memory = nullptr;
    WorldState world;
};

struct Quest {
    std::string title;
    std::string giver;
    std::string verb;
    std::string targetEntity;
    std::string location;
    std::string referencedEvent;
    std::string objective;
    std::vector<std::string> steps;
    bool valid = false;
};

struct Dialogue {
    std::string speaker;
    std::vector<std::string> lines;
    bool valid = false;
};

namespace detail {

inline std::string asciiLower(std::string text) {
    for (char& ch : text) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return text;
}

inline bool containsCI(const std::string& text, const std::string& sub) {
    return !sub.empty() && asciiLower(text).find(asciiLower(sub)) != std::string::npos;
}

inline std::string ucFirst(std::string text) {
    if (!text.empty()) text[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(text[0])));
    return text;
}

inline std::string noteSubject(const std::string& note) {
    const std::size_t sep = note.find(':');
    return sep == std::string::npos ? note : note.substr(sep + 1);
}

inline std::string goalVerb(const std::string& goal) {
    const std::string lower = asciiLower(goal);
    struct VerbRule {
        const char* verb;
        std::initializer_list<const char*> stems;
    };
    static const VerbRule kRules[] = {
        {"recover", {"retriev", "recover", "find", "fetch", "collect", "get "}},
        {"defend", {"defend", "guard", "protect"}},
        {"defeat", {"defeat", "hunt", "kill", "slay", "clear"}},
        {"deliver", {"deliver", "escort", "bring"}},
        {"reach", {"reach", "escape", "exit", "flee"}},
    };
    for (const auto& rule : kRules) {
        for (const char* stem : rule.stems) {
            if (lower.find(stem) != std::string::npos) return rule.verb;
        }
    }
    return "investigate";
}

inline Quest buildGroundedQuest(const std::string& giver, const WorldState& world, std::string verb,
                                std::string target, std::string location) {
    std::string refEvent;
    for (const auto& ev : world.events) {
        if (containsCI(ev, target) || containsCI(ev, location)) {
            refEvent = ev;
            break;
        }
    }
    if (refEvent.empty() && !world.events.empty()) refEvent = world.events.front();

    const std::string capVerb = ucFirst(verb);
    Quest q;
    q.giver = giver;
    q.verb = std::move(verb);
    q.targetEntity = target;
    q.location = location;
    q.referencedEvent = refEvent;
    q.title = capVerb + " the " + target;
    q.objective = capVerb + " the " + target + " at the " + location + ".";
    if (!refEvent.empty()) q.steps.push_back("Look into " + refEvent + ".");
    q.steps.push_back("Travel to the " + location + ".");
    q.steps.push_back(capVerb + " the " + target + ".");
    q.valid = true;
    return q;
}

} // namespace detail

inline Quest generateQuest(const QuestContext& ctx) {
    const WorldState& w = ctx.world;
    if (w.entities.empty() || w.locations.empty()) {
        Quest empty;
        empty.giver = ctx.npcName;
        return empty;
    }

    auto pickTarget = [&]() -> std::string {
        for (const auto& e : w.entities) {
            if (detail::containsCI(ctx.goal, e)) return e;
        }
        if (ctx.memory) {
            for (const auto& note : ctx.memory->notes()) {
                const std::string subj = detail::noteSubject(note);
                if (w.hasEntity(subj)) return subj;
            }
        }
        for (const auto& ev : w.events) {
            for (const auto& e : w.entities) {
                if (detail::containsCI(ev, e)) return e;
            }
        }
        return w.entities.front();
    };

    auto pickLocation = [&]() -> std::string {
        for (const auto& ev : w.events) {
            for (const auto& loc : w.locations) {
                if (detail::containsCI(ev, loc)) return loc;
            }
        }
        return w.locations.front();
    };

    return detail::buildGroundedQuest(ctx.npcName, w, detail::goalVerb(ctx.goal), pickTarget(), pickLocation());
}

inline Dialogue generateDialogue(const QuestContext& ctx, const Quest& quest) {
    Dialogue dlg;
    dlg.speaker = ctx.npcName;
    if (!quest.valid) return dlg;

    dlg.lines.push_back("I am " + ctx.npcName + ", and I could use your help.");
    dlg.lines.push_back("Please " + quest.verb + " the " + quest.targetEntity + " at the " + quest.location + ".");
    if (ctx.memory) {
        for (const auto& note : ctx.memory->notes()) {
            const std::string subj = detail::noteSubject(note);
            const bool inWorld = ctx.world.hasEntity(subj) ||
                                 std::any_of(ctx.world.events.begin(), ctx.world.events.end(),
                                             [&](const std::string& ev) { return detail::containsCI(ev, subj); });
            if (inWorld) {
                dlg.lines.push_back("I have not forgotten the " + subj + ".");
                break;
            }
        }
    }
    if (!quest.referencedEvent.empty()) {
        dlg.lines.push_back("Ever since " + quest.referencedEvent + ", we have needed aid.");
    }
    dlg.valid = true;
    return dlg;
}

inline Quest generateQuestLlm(const QuestContext& ctx, const CompletionFn& complete) {
    Quest invalid;
    invalid.giver = ctx.npcName;
    if (!complete) return invalid;

    std::string prompt = "Write a quest grounded ONLY in this world. Reply with "
                         "'key=value;' pairs: target, location, verb.";
    auto appendList = [&](const char* heading, const std::vector<std::string>& items) {
        prompt += heading;
        for (const auto& item : items) prompt += " [" + item + "]";
    };
    appendList("\nLocations:", ctx.world.locations);
    appendList("\nEntities:", ctx.world.entities);
    appendList("\nEvents:", ctx.world.events);
    prompt += "\nNPC: " + ctx.npcName + "\nGoal: " + ctx.goal;

    std::string target, location, verb;
    detail::forEachKvPair(complete(prompt), [&](const std::string& key, const std::string& val) {
        if (key == "target") target = val;
        else if (key == "location") location = val;
        else if (key == "verb") verb = val;
    });

    if (!ctx.world.hasEntity(target) || !ctx.world.hasLocation(location)) return invalid;

    std::string resolvedVerb = verb.empty() ? detail::goalVerb(ctx.goal) : detail::asciiLower(verb);
    return detail::buildGroundedQuest(ctx.npcName, ctx.world, std::move(resolvedVerb), std::move(target),
                                      std::move(location));
}

inline Quest authorQuest(const QuestContext& ctx, const CompletionFn& complete) {
    Quest q = generateQuestLlm(ctx, complete);
    return q.valid ? q : generateQuest(ctx);
}

} // namespace IKore::ai
