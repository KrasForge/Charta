#pragma once

#include "ai/Brain.h"

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <utility>

namespace IKore::ai {

using CompletionFn = std::function<std::string(const std::string& prompt)>;

namespace detail {

inline std::string stripWs(const std::string& text) {
    const std::size_t lo = text.find_first_not_of(" \t\r\n");
    if (lo == std::string::npos) return {};
    return text.substr(lo, text.find_last_not_of(" \t\r\n") - lo + 1);
}

// Splits semicolon-delimited "key=value;" replies and invokes onPair(trimmedKey, trimmedVal).
template <typename Fn>
inline void forEachKvPair(const std::string& text, Fn&& onPair) {
    std::size_t pos = 0;
    while (pos < text.size()) {
        const std::size_t semi = text.find(';', pos);
        const std::size_t stop = (semi == std::string::npos) ? text.size() : semi;
        const std::size_t eq = text.find('=', pos);
        if (eq != std::string::npos && eq < stop) {
            onPair(stripWs(text.substr(pos, eq - pos)), stripWs(text.substr(eq + 1, stop - eq - 1)));
        }
        pos = (semi == std::string::npos) ? text.size() : semi + 1;
    }
}

} // namespace detail

class LlmBrain : public IBrain {
public:
    explicit LlmBrain(CompletionFn complete, std::string systemPrompt = defaultSystemPrompt())
        : complete_(std::move(complete)), system_(std::move(systemPrompt)) {}

    bool usable() const noexcept { return static_cast<bool>(complete_); }

    Decision think(const BrainContext& ctx) override {
        if (!complete_) return {{}, {}, {}, "no LLM provider available", false};
        Decision out;
        if (!parseDecision(complete_(buildPrompt(ctx)), out)) {
            return {{}, {}, {}, "unparseable LLM reply", false};
        }
        return out;
    }

    const char* name() const override { return "LlmBrain"; }

    std::string buildPrompt(const BrainContext& ctx) const {
        std::string prompt = system_;
        prompt += "\nNPC: " + ctx.npcName;
        prompt += "\nGoal: " + (ctx.goal.empty() ? std::string("(none)") : ctx.goal);
        prompt += std::string("\nAt goal: ") + (ctx.atGoal() ? "yes" : "no");
        prompt += "\nPerceived now:";
        if (ctx.percepts.empty()) {
            prompt += " (nothing)";
        } else {
            for (const auto& pc : ctx.percepts) prompt += " [" + pc.type + ":" + pc.subject + "]";
        }
        prompt += "\nMemory:";
        if (!ctx.memory || ctx.memory->size() == 0) {
            prompt += " (empty)";
        } else {
            for (const auto& note : ctx.memory->notes()) prompt += " - " + note;
        }
        prompt += "\nReply with one JSON object: {\"action\": \"...\", \"target\": \"...\", \"rationale\": \"...\"}.";
        return prompt;
    }

    // Extracts JSON string fields from a reply that may contain surrounding prose; requires non-empty "action".
    static bool parseDecision(const std::string& reply, Decision& out) {
        std::string act;
        if (!readQuotedField(reply, "action", act) || act.empty()) return false;
        out.action = std::move(act);
        readQuotedField(reply, "target", out.target);
        readQuotedField(reply, "rationale", out.rationale);
        out.valid = true;
        return true;
    }

    static std::string defaultSystemPrompt() {
        return "You are an NPC decision-maker. Choose one action that pursues the goal "
               "and reacts to what is perceived.";
    }

private:
    static bool readQuotedField(const std::string& text, const std::string& key, std::string& out) {
        const std::string tag = "\"" + key + "\"";
        const std::size_t keyPos = text.find(tag);
        if (keyPos == std::string::npos) return false;
        const std::size_t colonPos = text.find(':', keyPos + tag.size());
        if (colonPos == std::string::npos) return false;
        const std::size_t openQuote = text.find('"', colonPos + 1);
        if (openQuote == std::string::npos) return false;

        std::string decoded;
        for (std::size_t i = openQuote + 1; i < text.size(); ++i) {
            const char ch = text[i];
            if (ch == '\\' && i + 1 < text.size()) {
                const char esc = text[++i];
                decoded += (esc == 'n') ? '\n' : (esc == 't' ? '\t' : esc);
            } else if (ch == '"') {
                out = std::move(decoded);
                return true;
            } else {
                decoded += ch;
            }
        }
        return false;
    }

    CompletionFn complete_;
    std::string system_;
};

class FallbackBrain : public IBrain {
public:
    FallbackBrain(std::unique_ptr<IBrain> primary, std::unique_ptr<IBrain> fallback)
        : primary_(std::move(primary)), fallback_(std::move(fallback)) {}

    Decision think(const BrainContext& ctx) override {
        if (primary_) {
            Decision res = primary_->think(ctx);
            if (res.valid) {
                usedPrimary_ = true;
                return res;
            }
        }
        usedPrimary_ = false;
        return fallback_ ? fallback_->think(ctx) : Decision{{}, {}, {}, {}, false};
    }

    const char* name() const override { return "FallbackBrain"; }
    bool lastUsedPrimary() const noexcept { return usedPrimary_; }

private:
    std::unique_ptr<IBrain> primary_;
    std::unique_ptr<IBrain> fallback_;
    bool usedPrimary_ = false;
};

} // namespace IKore::ai
