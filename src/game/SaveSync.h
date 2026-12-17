#pragma once

#include "game/LevelShare.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace IKore::game {

inline constexpr int kSaveVersion = 2;

struct LevelProgressEntry {
    int bestStars = 0;
    int bestTimeMs = 0;

    bool operator==(const LevelProgressEntry& rhs) const {
        return bestStars == rhs.bestStars && bestTimeMs == rhs.bestTimeMs;
    }
    bool operator!=(const LevelProgressEntry& rhs) const { return !(*this == rhs); }
};

struct SaveData {
    int version = kSaveVersion;
    std::string profile;
    std::map<std::string, LevelProgressEntry> progress;
    std::map<std::string, std::string> settings;
    std::vector<std::string> authoredLevels;
    std::vector<std::string> savedReplays;
    std::uint64_t updatedAt = 0;

    bool operator==(const SaveData& rhs) const {
        return version == rhs.version && profile == rhs.profile && progress == rhs.progress &&
               settings == rhs.settings && authoredLevels == rhs.authoredLevels &&
               savedReplays == rhs.savedReplays && updatedAt == rhs.updatedAt;
    }
    bool operator!=(const SaveData& rhs) const { return !(*this == rhs); }
};

namespace detail {

inline std::string encTok(const std::string& plain) { return base64Encode(plain); }

inline std::string decodeSaveToken(const std::string& token) {
    std::string plain;
    return base64Decode(token, plain) ? plain : std::string{};
}

inline std::string decTok(const std::string& token) { return decodeSaveToken(token); }

} // namespace detail

inline std::string serialize(const SaveData& data) {
    std::string out;
    out += "save " + std::to_string(data.version) + "\n";
    out += "profile " + detail::encTok(data.profile) + "\n";
    out += "clock " + std::to_string(data.updatedAt) + "\n";
    for (const auto& [k, v] : data.settings) {
        out += "setting " + detail::encTok(k) + " " + detail::encTok(v) + "\n";
    }
    for (const auto& [id, rec] : data.progress) {
        out += "progress " + detail::encTok(id) + " " + std::to_string(rec.bestStars) + " " +
               std::to_string(rec.bestTimeMs) + "\n";
    }
    for (const auto& code : data.authoredLevels) out += "level " + code + "\n";
    for (const auto& code : data.savedReplays) out += "replay " + code + "\n";
    return out;
}

inline void migrate(SaveData& data, int fromVersion) {
    (void)fromVersion;
    data.version = kSaveVersion;
}

inline SaveData deserialize(const std::string& text) {
    SaveData data;
    int sourceVersion = kSaveVersion;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        std::istringstream row(line);
        std::string tag;
        if (!(row >> tag)) continue;
        if (tag == "save") {
            row >> sourceVersion;
        } else if (tag == "profile") {
            std::string encoded;
            if (row >> encoded) data.profile = detail::decodeSaveToken(encoded);
        } else if (tag == "clock") {
            row >> data.updatedAt;
        } else if (tag == "setting") {
            std::string ek, ev;
            if (row >> ek) {
                row >> ev;
                data.settings[detail::decodeSaveToken(ek)] = detail::decodeSaveToken(ev);
            }
        } else if (tag == "progress") {
            std::string eid;
            int stars = 0;
            int timeMs = 0;
            if (row >> eid >> stars) {
                row >> timeMs; // v1 rows omit timeMs, leaving it 0.
                data.progress[detail::decodeSaveToken(eid)] = {stars, timeMs};
            }
        } else if (tag == "level") {
            std::string code;
            if (row >> code) data.authoredLevels.push_back(std::move(code));
        } else if (tag == "replay") {
            std::string code;
            if (row >> code) data.savedReplays.push_back(std::move(code));
        }
    }
    migrate(data, sourceVersion);
    return data;
}

inline std::string frameSave(const std::string& payload) {
    return "IKSAVE1 " + std::to_string(detail::fnv1a64(payload)) + "\n" + payload;
}

inline bool unframeSave(const std::string& framed, std::string& payload) {
    payload.clear();
    const std::size_t split = framed.find('\n');
    if (split == std::string::npos) return false;
    std::istringstream header(framed.substr(0, split));
    std::string tag, digestText;
    if (!(header >> tag >> digestText) || tag != "IKSAVE1") return false;
    std::uint64_t expected = 0;
    try {
        expected = static_cast<std::uint64_t>(std::stoull(digestText));
    } catch (...) {
        return false;
    }
    std::string body = framed.substr(split + 1);
    if (detail::fnv1a64(body) != expected) return false;
    payload = std::move(body);
    return true;
}

struct SaveStorage {
    virtual ~SaveStorage() = default;
    virtual bool read(const std::string& key, std::string& out) const = 0;
    virtual bool write(const std::string& key, const std::string& data) = 0;
};

class MemoryStorage : public SaveStorage {
public:
    bool read(const std::string& key, std::string& out) const override {
        const auto it = blobs_.find(key);
        if (it == blobs_.end()) return false;
        out = it->second;
        return true;
    }

    bool write(const std::string& key, const std::string& data) override {
        blobs_[key] = data;
        return true;
    }

    bool has(const std::string& key) const { return blobs_.find(key) != blobs_.end(); }

    void truncate(const std::string& key, std::size_t keep) {
        const auto it = blobs_.find(key);
        if (it != blobs_.end() && keep < it->second.size()) it->second.resize(keep);
    }

private:
    std::map<std::string, std::string> blobs_;
};

class FileStorage : public SaveStorage {
public:
    bool read(const std::string& key, std::string& out) const override {
        std::ifstream file(key, std::ios::binary);
        if (!file) return false;
        std::ostringstream buf;
        buf << file.rdbuf();
        out = buf.str();
        return true;
    }

    bool write(const std::string& key, const std::string& data) override {
        const std::string staging = key + ".tmp";
        {
            std::ofstream file(staging, std::ios::binary | std::ios::trunc);
            if (!file) return false;
            file.write(data.data(), static_cast<std::streamsize>(data.size()));
            file.flush();
            if (!file) return false;
        }
        return std::rename(staging.c_str(), key.c_str()) == 0;
    }
};

struct LoadResult {
    bool ok = false;        // False only when key is absent in storage.
    bool recovered = false; // True when corrupt/truncated data fell back to defaults.
    SaveData data;
};

class SaveManager {
public:
    explicit SaveManager(SaveStorage& storage) : storage_(storage) {}

    bool save(const std::string& key, const SaveData& data) {
        return storage_.write(key, frameSave(serialize(data)));
    }

    LoadResult load(const std::string& key) {
        std::string raw;
        if (!storage_.read(key, raw)) return {};
        std::string body;
        if (!unframeSave(raw, body)) return {true, true, {}};
        return {true, false, deserialize(body)};
    }

private:
    SaveStorage& storage_;
};

struct SyncOutcome {
    enum Source { Local, Remote, Equal };
    Source source = Equal;
    SaveData merged;
};

inline SyncOutcome syncLastWriterWins(const SaveData& local, const SaveData& remote) {
    if (local.updatedAt > remote.updatedAt) return {SyncOutcome::Local, local};
    if (remote.updatedAt > local.updatedAt) return {SyncOutcome::Remote, remote};
    // Deterministic hash tie-break so argument order never changes the winning SaveData.
    const std::uint64_t lh = detail::fnv1a64(serialize(local));
    const std::uint64_t rh = detail::fnv1a64(serialize(remote));
    if (rh > lh) return {SyncOutcome::Remote, remote};
    return {rh == lh ? SyncOutcome::Equal : SyncOutcome::Local, local};
}

class CloudSync {
public:
    explicit CloudSync(SaveStorage& remote) : remote_(remote) {}

    bool push(const std::string& key, const SaveData& data) {
        return remote_.write(key, frameSave(serialize(data)));
    }

    SaveData pull(const std::string& key) {
        std::string raw, body;
        if (!remote_.read(key, raw) || !unframeSave(raw, body)) return {};
        return deserialize(body);
    }

    SyncOutcome reconcile(const std::string& key, const SaveData& local) {
        SyncOutcome outcome = syncLastWriterWins(local, pull(key));
        push(key, outcome.merged);
        return outcome;
    }

private:
    SaveStorage& remote_;
};

inline void addAuthoredLevel(SaveData& s, const std::string& levelJson) {
    s.authoredLevels.push_back(encodeShare(levelJson));
}

inline void addReplay(SaveData& s, const std::string& replayText) {
    s.savedReplays.push_back(encodeShare(replayText));
}

struct ImportResult {
    bool ok = false;
    std::string payload;
};

inline ImportResult importShared(SaveData& s, const std::string& shareString, bool asReplay = false) {
    const ShareImport decoded = decodeShare(shareString);
    if (!decoded.ok) return {};
    (asReplay ? s.savedReplays : s.authoredLevels).push_back(shareString);
    return {true, decoded.levelJson};
}

} // namespace IKore::game
