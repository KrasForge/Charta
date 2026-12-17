#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace IKore::net {

struct ChecksumTrace {
    std::vector<std::uint64_t> hashes;

    void record(std::uint64_t hash) { hashes.push_back(hash); }
    std::size_t size() const noexcept { return hashes.size(); }
    std::uint64_t at(std::size_t tick) const { return hashes[tick]; }
};

struct DesyncReport {
    bool desynced = false;
    int tick = -1;
    std::uint64_t localHash = 0;
    std::uint64_t remoteHash = 0;
    std::string detail;

    std::string summary() const {
        if (!desynced) return "in sync";
        std::ostringstream oss;
        oss << "desync at tick " << tick << ": local=0x" << std::hex << std::setfill('0')
            << std::setw(16) << localHash << " remote=0x" << std::setw(16) << remoteHash;
        if (!detail.empty()) oss << " | " << detail;
        return oss.str();
    }
};

inline DesyncReport firstDivergence(const ChecksumTrace& local, const ChecksumTrace& remote) {
    const std::size_t shared = std::min(local.size(), remote.size());
    for (std::size_t idx = 0; idx < shared; ++idx) {
        if (local.at(idx) != remote.at(idx)) {
            return {true, static_cast<int>(idx), local.at(idx), remote.at(idx), "checksum mismatch"};
        }
    }
    if (local.size() != remote.size()) {
        return {true, static_cast<int>(shared), 0, 0,
                "trace length mismatch (local " + std::to_string(local.size()) + " vs remote " +
                    std::to_string(remote.size()) + ")"};
    }
    return {};
}

template <class State, class DiffFn>
DesyncReport diagnoseStates(const std::vector<State>& local, const std::vector<State>& remote,
                            DiffFn diff) {
    const std::size_t shared = std::min(local.size(), remote.size());
    for (std::size_t idx = 0; idx < shared; ++idx) {
        std::string reason = diff(static_cast<int>(idx), local[idx], remote[idx]);
        if (!reason.empty()) {
            return {true, static_cast<int>(idx), 0, 0, std::move(reason)};
        }
    }
    if (local.size() != remote.size()) {
        return {true, static_cast<int>(shared), 0, 0, "trace length mismatch"};
    }
    return {};
}

template <class Input>
struct InputLog {
    std::uint64_t seed = 0;
    int numPlayers = 0;
    std::vector<std::vector<Input>> ticks;

    void record(const std::vector<Input>& perPlayer) { ticks.push_back(perPlayer); }
    std::size_t size() const noexcept { return ticks.size(); }
};

template <class State, class Input, class StepFn, class HashFn>
ChecksumTrace replay(const InputLog<Input>& log, State state, StepFn step, HashFn hash) {
    ChecksumTrace trace;
    trace.hashes.reserve(log.ticks.size());
    for (std::size_t idx = 0; idx < log.ticks.size(); ++idx) {
        step(state, log.ticks[idx], static_cast<int>(idx));
        trace.record(hash(state));
    }
    return trace;
}

template <class Input, class EncodeFn>
std::string serializeLog(const InputLog<Input>& log, EncodeFn encode) {
    std::ostringstream oss;
    oss << log.seed << ' ' << log.numPlayers << ' ' << log.ticks.size() << '\n';
    for (const auto& row : log.ticks) {
        for (std::size_t p = 0; p < row.size(); ++p) {
            if (p > 0) oss << ' ';
            oss << encode(row[p]);
        }
        oss << '\n';
    }
    return oss.str();
}

template <class Input, class DecodeFn>
InputLog<Input> parseLog(const std::string& text, DecodeFn decode) {
    InputLog<Input> log;
    std::istringstream iss(text);
    std::size_t count = 0;
    if (!(iss >> log.seed >> log.numPlayers >> count) || log.numPlayers < 0) return log;
    log.ticks.reserve(count);
    for (std::size_t t = 0; t < count; ++t) {
        std::vector<Input> row;
        row.reserve(static_cast<std::size_t>(log.numPlayers));
        for (int p = 0; p < log.numPlayers; ++p) {
            std::string tok;
            iss >> tok;
            row.push_back(decode(tok));
        }
        log.ticks.push_back(std::move(row));
    }
    return log;
}

} // namespace IKore::net
