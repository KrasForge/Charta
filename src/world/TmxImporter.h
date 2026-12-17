#pragma once

#include "core/ecs/Registry.h"
#include "core/ecs/components/Components.h"
#include "world/detail/XmlScan.h"

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace IKore::world {

struct TileInstance {
    std::uint32_t gid = 0;
    int col = 0;
    int row = 0;
    ecs::Vec3 center{};
    ecs::Vec3 size{1.0f, 1.0f, 1.0f};
};

struct ObjectInstance {
    std::string name;
    std::string type;
    std::uint32_t gid = 0;
    ecs::Vec3 center{};
    ecs::Vec3 size{};
};

struct TileLevel {
    int width = 0;
    int height = 0;
    int tileWidth = 0;
    int tileHeight = 0;
    std::vector<TileInstance> tiles;
    std::vector<ObjectInstance> objects;
};

struct TmxImportOptions {
    float scale = 1.0f;
    float tileWorldHeight = 1.0f;
};

inline TileLevel importString(const std::string& tmx, const TmxImportOptions& options = {}) {
    constexpr std::uint32_t kGidMask = 0x1FFFFFFFu; // strip Tiled flip flags
    TileLevel lvl;

    if (const std::size_t mapIdx = tmx.find("<map"); mapIdx != std::string::npos) {
        std::size_t next = 0;
        const std::string attrs = detail::xmlTagAttrs(tmx, mapIdx, next);
        lvl.width = detail::xmlInt(detail::xmlAttr(attrs, "width"));
        lvl.height = detail::xmlInt(detail::xmlAttr(attrs, "height"));
        lvl.tileWidth = detail::xmlInt(detail::xmlAttr(attrs, "tilewidth"));
        lvl.tileHeight = detail::xmlInt(detail::xmlAttr(attrs, "tileheight"));
    }

    const float sc = options.scale;
    const float cellW = static_cast<float>(lvl.tileWidth) * sc;
    const float cellH = static_cast<float>(lvl.tileHeight) * sc;
    const float halfY = options.tileWorldHeight * 0.5f;

    std::size_t cursor = 0;
    while ((cursor = tmx.find("<layer", cursor)) != std::string::npos) {
        std::size_t afterLayer = 0;
        const std::string layerAttrs = detail::xmlTagAttrs(tmx, cursor, afterLayer);
        const int layerW = detail::xmlInt(detail::xmlAttr(layerAttrs, "width"), lvl.width);
        const std::size_t layerClose = tmx.find("</layer>", afterLayer);
        const std::size_t dataOpen = tmx.find("<data", afterLayer);
        if (dataOpen == std::string::npos || (layerClose != std::string::npos && dataOpen > layerClose)) {
            cursor = afterLayer;
            continue;
        }
        std::size_t afterData = 0;
        const std::string dataAttrs = detail::xmlTagAttrs(tmx, dataOpen, afterData);
        const std::size_t dataClose = tmx.find("</data>", afterData);
        if (detail::xmlAttr(dataAttrs, "encoding").find("csv") != std::string::npos &&
            dataClose != std::string::npos) {
            const std::string body = tmx.substr(afterData, dataClose - afterData);
            int cellIdx = 0;
            std::size_t k = 0;
            while (k < body.size()) {
                if (!std::isdigit(static_cast<unsigned char>(body[k]))) {
                    ++k;
                    continue;
                }
                char* stop = nullptr;
                const auto raw = std::strtoul(body.c_str() + k, &stop, 10);
                k = static_cast<std::size_t>(stop - body.c_str());
                const auto gid = static_cast<std::uint32_t>(raw) & kGidMask;
                const int col = layerW > 0 ? cellIdx % layerW : 0;
                const int row = layerW > 0 ? cellIdx / layerW : 0;
                ++cellIdx;
                if (gid == 0) continue;
                lvl.tiles.push_back(TileInstance{
                    gid,
                    col,
                    row,
                    {(static_cast<float>(col) + 0.5f) * cellW, halfY, (static_cast<float>(row) + 0.5f) * cellH},
                    {cellW, options.tileWorldHeight, cellH},
                });
            }
        }
        cursor = dataClose == std::string::npos ? afterData : dataClose + 7;
    }

    cursor = 0;
    while ((cursor = tmx.find("<object", cursor)) != std::string::npos) {
        const std::size_t tail = cursor + 7;
        const char nextCh = tail < tmx.size() ? tmx[tail] : '\0';
        if (!std::isspace(static_cast<unsigned char>(nextCh)) && nextCh != '/' && nextCh != '>') {
            cursor = tail;
            continue;
        }
        std::size_t afterObj = 0;
        const std::string attrs = detail::xmlTagAttrs(tmx, cursor, afterObj);
        cursor = afterObj;

        const double x = detail::xmlDouble(detail::xmlAttr(attrs, "x"));
        const double y = detail::xmlDouble(detail::xmlAttr(attrs, "y"));
        const double w = detail::xmlDouble(detail::xmlAttr(attrs, "width"));
        const double h = detail::xmlDouble(detail::xmlAttr(attrs, "height"));
        const auto gid =
            static_cast<std::uint32_t>(std::strtoul(detail::xmlAttr(attrs, "gid").c_str(), nullptr, 10)) &
            kGidMask;
        lvl.objects.push_back(ObjectInstance{
            detail::xmlAttr(attrs, "name"),
            detail::xmlAttr(attrs, "type"),
            gid,
            {static_cast<float>(x + w * 0.5) * sc, 0.0f, static_cast<float>(y + h * 0.5) * sc},
            {static_cast<float>(w) * sc, 0.0f, static_cast<float>(h) * sc},
        });
    }

    return lvl;
}

inline std::size_t emitToRegistry(const TileLevel& lvl, ecs::Registry& reg) {
    std::size_t total = 0;
    for (const auto& t : lvl.tiles) {
        const ecs::Entity e = reg.create();
        reg.add<ecs::Transform>(e, ecs::Transform{t.center, {}, t.size});
        ++total;
    }
    for (const auto& obj : lvl.objects) {
        const ecs::Entity e = reg.create();
        reg.add<ecs::Transform>(e, ecs::Transform{obj.center, {}, obj.size});
        ++total;
    }
    return total;
}

} // namespace IKore::world
