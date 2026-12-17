#pragma once

#include "game/Leaderboard.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace IKore::game {

namespace detail {

class BinWriter {
public:
    void reserve(std::size_t bytes) { buf_.reserve(bytes); }

    void writeU32(std::uint32_t v) {
        for (int shift = 0; shift < 32; shift += 8) buf_.push_back(static_cast<char>((v >> shift) & 0xFFu));
    }

    void writeU64(std::uint64_t v) {
        for (int shift = 0; shift < 64; shift += 8) buf_.push_back(static_cast<char>((v >> shift) & 0xFFu));
    }

    void writeF32(float v) {
        std::uint32_t raw = 0;
        std::memcpy(&raw, &v, sizeof(raw));
        writeU32(raw);
    }

    void writeF64(double v) {
        std::uint64_t raw = 0;
        std::memcpy(&raw, &v, sizeof(raw));
        writeU64(raw);
    }

    void writeBytes(const std::string& bytes) { buf_.append(bytes); }

    void writeInputs(const std::vector<GameInput>& inputs) {
        writeU32(static_cast<std::uint32_t>(inputs.size()));
        for (const auto& cmd : inputs) {
            writeF32(cmd.moveX);
            writeF32(cmd.moveZ);
        }
    }

    std::string take() { return std::move(buf_); }

private:
    std::string buf_;
};

class BinReader {
public:
    explicit BinReader(const std::string& src) noexcept : src_(src) {}

    std::size_t remaining() const noexcept { return src_.size() - pos_; }
    bool eof() const noexcept { return pos_ == src_.size(); }

    bool readU32(std::uint32_t& dst) noexcept {
        if (remaining() < 4) return false;
        std::uint32_t val = 0;
        for (int shift = 0; shift < 32; shift += 8) {
            val |= static_cast<std::uint32_t>(static_cast<unsigned char>(src_[pos_++])) << shift;
        }
        dst = val;
        return true;
    }

    bool readU64(std::uint64_t& dst) noexcept {
        if (remaining() < 8) return false;
        std::uint64_t val = 0;
        for (int shift = 0; shift < 64; shift += 8) {
            val |= static_cast<std::uint64_t>(static_cast<unsigned char>(src_[pos_++])) << shift;
        }
        dst = val;
        return true;
    }

    bool readF32(float& dst) noexcept {
        std::uint32_t raw = 0;
        if (!readU32(raw)) return false;
        std::memcpy(&dst, &raw, sizeof(dst));
        return true;
    }

    bool readF64(double& dst) noexcept {
        std::uint64_t raw = 0;
        if (!readU64(raw)) return false;
        std::memcpy(&dst, &raw, sizeof(dst));
        return true;
    }

    bool readBytes(std::size_t len, std::string& dst) {
        if (len > remaining()) return false;
        dst.assign(src_, pos_, len);
        pos_ += len;
        return true;
    }

    bool readInputs(std::vector<GameInput>& dst) {
        std::uint32_t count = 0;
        if (!readU32(count)) return false;
        if (static_cast<std::uint64_t>(count) * 8ULL > remaining()) return false;
        dst.clear();
        dst.reserve(count);
        for (std::uint32_t i = 0; i < count; ++i) {
            GameInput cmd;
            if (!readF32(cmd.moveX) || !readF32(cmd.moveZ)) return false;
            dst.push_back(cmd);
        }
        return true;
    }

private:
    const std::string& src_;
    std::size_t pos_ = 0;
};

struct ShareEnvelope {
    std::string levelCode;
    std::string payloadCode;
    std::string payload;
};

inline std::string taggedPayloadCode(const char* tag, const std::string& payload) {
    return std::string(tag) + base32Crockford(fnv1a64(payload), 13);
}

inline std::string encodeEnvelope(const std::string& prefix, const std::string& levelJson,
                                  const char* payloadTag, const std::string& payload) {
    return prefix + shareCodeFor(levelJson) + ":" + taggedPayloadCode(payloadTag, payload) + ":" +
           base64Encode(payload);
}

inline bool decodeEnvelope(const std::string& wire, const std::string& prefix, const char* payloadTag,
                           ShareEnvelope& out) {
    if (wire.size() <= prefix.size() || wire.compare(0, prefix.size(), prefix) != 0) return false;
    const std::size_t sep1 = wire.find(':', prefix.size());
    if (sep1 == std::string::npos) return false;
    const std::size_t sep2 = wire.find(':', sep1 + 1);
    if (sep2 == std::string::npos) return false;

    out.levelCode = wire.substr(prefix.size(), sep1 - prefix.size());
    out.payloadCode = wire.substr(sep1 + 1, sep2 - sep1 - 1);
    if (!base64Decode(wire.substr(sep2 + 1), out.payload)) return false;
    return taggedPayloadCode(payloadTag, out.payload) == out.payloadCode;
}

} // namespace detail

inline const std::string& ghostSharePrefix() {
    static const std::string kPrefix = "DDG1:";
    return kPrefix;
}

// Wire payload: little-endian IEEE-754 f64 dt, u32 count, then count pairs of f32 (moveX, moveZ).
inline std::string encodeGhost(const std::string& levelJson, const RunTrace& trace) {
    detail::BinWriter writer;
    writer.reserve(12 + trace.inputs.size() * 8);
    writer.writeF64(trace.dt);
    writer.writeInputs(trace.inputs);
    return detail::encodeEnvelope(ghostSharePrefix(), levelJson, "DG-", writer.take());
}

struct GhostImport {
    bool ok = false;
    std::string levelCode;
    std::string traceCode;
    RunTrace trace;
};

inline std::string peekGhostLevelCode(const std::string& share) {
    const std::string& prefix = ghostSharePrefix();
    if (share.size() <= prefix.size() || share.compare(0, prefix.size(), prefix) != 0) return {};
    const std::size_t sep = share.find(':', prefix.size());
    return sep == std::string::npos ? std::string{} : share.substr(prefix.size(), sep - prefix.size());
}

inline GhostImport decodeGhost(const std::string& share, const std::string& expectedLevelJson) {
    detail::ShareEnvelope env;
    if (!detail::decodeEnvelope(share, ghostSharePrefix(), "DG-", env)) return {};
    if (env.levelCode != shareCodeFor(expectedLevelJson)) return {};

    detail::BinReader reader(env.payload);
    RunTrace trace;
    if (!reader.readF64(trace.dt) || !reader.readInputs(trace.inputs) || !reader.eof()) return {};
    return {true, std::move(env.levelCode), std::move(env.payloadCode), std::move(trace)};
}

class GhostPlayback {
public:
    GhostPlayback(const std::string& levelJson, const RunTrace& trace) : trace_(trace) {
        LevelSpec spec;
        if (fromLevelJson(levelJson, spec)) {
            game_ = loadGame(convert(spec));
            valid_ = true;
        }
    }

    bool valid() const noexcept { return valid_; }
    std::size_t tick() const noexcept { return tick_; }
    ecs::Vec3 position() const noexcept { return game_.playerPosition; }
    const DungeonGame& game() const noexcept { return game_; }

    bool finished() const noexcept {
        return !valid_ || tick_ >= trace_.inputs.size() || game_.status != GameStatus::Playing;
    }

    bool step() {
        if (finished()) return false;
        game_.update(trace_.inputs[tick_++], static_cast<float>(trace_.dt));
        return true;
    }

private:
    DungeonGame game_;
    RunTrace trace_;
    std::size_t tick_ = 0;
    bool valid_ = false;
};

} // namespace IKore::game
