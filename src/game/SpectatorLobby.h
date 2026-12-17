#pragma once

#include "game/Replay.h"
#include "game/SpectatorUi.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace IKore::game {

struct LobbyEntry {
    std::string id;
    std::string title;
    bool live = false;
    int players = 0;
    std::int64_t updatedAt = 0; // caller-supplied ordering timestamp
    std::string replayCode;
};

class SpectatorLobby {
public:
    // Optional match pointer must outlive this lobby when non-null.
    void addLive(const std::string& id, const std::string& title, int players,
                 std::int64_t updatedAt, const VersusFFA* match = nullptr) {
        records_.push_back({LobbyEntry{id, title, true, players, updatedAt, {}}, match});
    }

    void addFinished(const std::string& id, const std::string& title, int players,
                     std::int64_t updatedAt, const std::string& replayCode) {
        records_.push_back({LobbyEntry{id, title, false, players, updatedAt, replayCode}, nullptr});
    }

    std::size_t size() const { return records_.size(); }

    // Ordered: live first, then descending updatedAt, then ascending id.
    std::vector<LobbyEntry> list() const {
        std::vector<LobbyEntry> ranked;
        ranked.reserve(records_.size());
        for (const auto& rec : records_) ranked.push_back(rec.entry);
        std::stable_sort(ranked.begin(), ranked.end(),
                         [](const LobbyEntry& lhs, const LobbyEntry& rhs) {
                             if (lhs.live != rhs.live) return lhs.live;
                             if (lhs.updatedAt != rhs.updatedAt) return lhs.updatedAt > rhs.updatedAt;
                             return lhs.id < rhs.id;
                         });
        return ranked;
    }

    bool liveStandings(const std::string& id, std::vector<std::string>& out) const {
        for (const auto& rec : records_) {
            if (rec.entry.id != id) continue;
            if (!rec.entry.live || rec.match == nullptr) return false;
            out = ffaStandingsLines(*rec.match);
            return true;
        }
        return false;
    }

    ReplayScrubber openReplay(const std::string& id) const {
        for (const auto& rec : records_) {
            if (!rec.entry.live && rec.entry.id == id) return openCode(rec.entry.replayCode);
        }
        return ReplayScrubber(Replay{});
    }

    static ReplayScrubber openCode(const std::string& code) {
        Replay decoded;
        return decodeReplay(code, decoded) ? ReplayScrubber(std::move(decoded))
                                           : ReplayScrubber(Replay{});
    }

private:
    struct Record {
        LobbyEntry entry;
        const VersusFFA* match = nullptr;
    };

    std::vector<Record> records_;
};

} // namespace IKore::game
