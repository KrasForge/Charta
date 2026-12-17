#pragma once

#include "game/LevelCatalog.h"
#include "game/LevelFormat.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace IKore::game {

enum class Feed { New, Top, Hot };

struct LevelPreview {
    bool valid = false;
    std::string code;
    std::string title;
    std::string author;
    int wallCount = 0;
    int coinCount = 0;
    int enemyCount = 0;
    bool hasPlayer = false;
    bool hasExit = false;
    int width = 0;
    int height = 0;
    std::string ascii;

    bool playable() const { return valid && hasPlayer && hasExit; }
};

inline LevelPreview buildPreview(const LevelEntry& entry, int gridW = 24, int gridH = 12) {
    LevelPreview out;
    out.code = entry.code;
    out.title = entry.title;
    out.author = entry.author;
    const int w = std::max(1, gridW);
    const int h = std::max(1, gridH);
    out.width = w;
    out.height = h;

    LevelSpec spec;
    if (!fromLevelJson(entry.levelJson, spec)) return out;
    out.valid = true;
    out.wallCount = static_cast<int>(spec.walls.size());

    float loX = std::numeric_limits<float>::max();
    float hiX = -std::numeric_limits<float>::max();
    float loZ = std::numeric_limits<float>::max();
    float hiZ = -std::numeric_limits<float>::max();
    bool hasPts = false;
    const auto fit = [&](float x, float z) noexcept {
        loX = std::min(loX, x);
        hiX = std::max(hiX, x);
        loZ = std::min(loZ, z);
        hiZ = std::max(hiZ, z);
        hasPts = true;
    };
    for (const auto& wall : spec.walls) {
        for (const auto& p : wall.polyline) fit(p.x, p.z);
    }
    for (const auto& sym : spec.symbols) fit(sym.position.x, sym.position.z);
    if (!hasPts) loX = hiX = loZ = hiZ = 0.0f;

    const float spanX = (hiX - loX > 1e-6f) ? (hiX - loX) : 1.0f;
    const float spanZ = (hiZ - loZ > 1e-6f) ? (hiZ - loZ) : 1.0f;
    const auto toCol = [&](float x) noexcept {
        return std::clamp(static_cast<int>(std::lround((x - loX) / spanX * static_cast<float>(w - 1))), 0, w - 1);
    };
    const auto toRow = [&](float z) noexcept {
        return std::clamp(static_cast<int>(std::lround((z - loZ) / spanZ * static_cast<float>(h - 1))), 0, h - 1);
    };

    std::vector<char> canvas(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), ' ');
    const auto plot = [&](int cx, int cy, char ch) noexcept {
        canvas[static_cast<std::size_t>(cy) * static_cast<std::size_t>(w) + cx] = ch;
    };

    for (const auto& wall : spec.walls) {
        for (std::size_t i = 0; i + 1 < wall.polyline.size(); ++i) {
            int x = toCol(wall.polyline[i].x);
            int y = toRow(wall.polyline[i].z);
            const int tx = toCol(wall.polyline[i + 1].x);
            const int ty = toRow(wall.polyline[i + 1].z);
            const int dx = std::abs(tx - x);
            const int dy = -std::abs(ty - y);
            const int sx = x < tx ? 1 : -1;
            const int sy = y < ty ? 1 : -1;
            int err = dx + dy;
            for (;;) {
                plot(x, y, '#');
                if (x == tx && y == ty) break;
                const int e2 = 2 * err;
                if (e2 >= dy) {
                    err += dy;
                    x += sx;
                }
                if (e2 <= dx) {
                    err += dx;
                    y += sy;
                }
            }
        }
    }

    for (const auto& sym : spec.symbols) {
        char glyph = '?';
        if (sym.type == "player" || sym.type == "start") {
            glyph = 'P';
            out.hasPlayer = true;
        } else if (sym.type == "exit") {
            glyph = 'E';
            out.hasExit = true;
        } else if (sym.type == "coin") {
            glyph = 'o';
            ++out.coinCount;
        } else if (sym.type == "enemy") {
            glyph = 'x';
            ++out.enemyCount;
        } else if (sym.type == "door" || sym.type == "keydoor") {
            glyph = 'D';
        }
        plot(toCol(sym.position.x), toRow(sym.position.z), glyph);
    }

    out.ascii.reserve(static_cast<std::size_t>(w + 1) * static_cast<std::size_t>(h));
    for (int r = 0; r < h; ++r) {
        out.ascii.append(canvas.data() + static_cast<std::size_t>(r) * static_cast<std::size_t>(w),
                         static_cast<std::size_t>(w));
        out.ascii.push_back('\n');
    }
    return out;
}

class LevelBrowser {
public:
    explicit LevelBrowser(LevelCatalog& catalog, std::int64_t now = 0, std::size_t limit = 50)
        : catalog_(&catalog), clock_(now), pageSize_(limit) {
        refresh();
    }

    void setFeed(Feed feed) {
        feed_ = feed;
        refresh();
    }
    Feed feed() const { return feed_; }

    void setNow(std::int64_t now) {
        clock_ = now;
        if (feed_ == Feed::Hot) refresh();
    }

    void refresh() {
        if (feed_ == Feed::New) page_ = catalog_->browseNew(pageSize_);
        else if (feed_ == Feed::Top) page_ = catalog_->browseTop(pageSize_);
        else page_ = catalog_->browseHot(clock_, pageSize_);

        if (page_.empty()) cursor_ = 0;
        else cursor_ = std::min(cursor_, page_.size() - 1);
    }

    const std::vector<LevelEntry>& entries() const { return page_; }
    std::size_t size() const { return page_.size(); }
    bool empty() const { return page_.empty(); }
    std::size_t selectedIndex() const { return cursor_; }
    const LevelEntry* selected() const { return page_.empty() ? nullptr : &page_[cursor_]; }

    bool select(std::size_t index) {
        if (index >= page_.size()) return false;
        cursor_ = index;
        return true;
    }

    void moveSelection(int delta) {
        if (page_.empty()) return;
        const auto pos = std::clamp<long long>(static_cast<long long>(cursor_) + delta, 0,
                                               static_cast<long long>(page_.size()) - 1);
        cursor_ = static_cast<std::size_t>(pos);
    }

    LevelPreview preview(int gridW = 24, int gridH = 12) const {
        const auto* cur = selected();
        return cur ? buildPreview(*cur, gridW, gridH) : LevelPreview{};
    }

    bool play(std::string& outJson) {
        const auto* cur = selected();
        if (!cur) return false;
        catalog_->recordPlay(cur->code);
        outJson = cur->levelJson;
        return true;
    }

private:
    LevelCatalog* catalog_ = nullptr;
    Feed feed_ = Feed::New;
    std::int64_t clock_ = 0;
    std::size_t pageSize_ = 50;
    std::size_t cursor_ = 0;
    std::vector<LevelEntry> page_;
};

} // namespace IKore::game
