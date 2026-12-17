#pragma once

#include "game/GhostReplay.h"
#include "game/LevelShare.h"

#include <cctype>
#include <cstddef>
#include <string>

namespace IKore::game {

inline constexpr const char* kDefaultShareBaseUrl = "https://charta.app/play";
inline constexpr std::size_t kMaxShareLinkBytes = 2u * 1024u * 1024u;
inline constexpr std::size_t kMaxDecodedLevelBytes = 1024u * 1024u;

enum class ShareLinkKind { Invalid, Level, Ghost };

struct ParsedShareLink {
    bool ok = false;
    ShareLinkKind kind = ShareLinkKind::Invalid;
    std::string rawCode;
    std::string code;
    std::string levelJson;
    GhostImport ghost;
    std::string error;
};

namespace detail {

inline std::string trimWhitespace(const std::string& s) {
    std::size_t lo = 0;
    while (lo < s.size() && std::isspace(static_cast<unsigned char>(s[lo]))) ++lo;
    std::size_t hi = s.size();
    while (hi > lo && std::isspace(static_cast<unsigned char>(s[hi - 1]))) --hi;
    return s.substr(lo, hi - lo);
}

inline int hexNibble(char ch) noexcept {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return 10 + (ch - 'a');
    if (ch >= 'A' && ch <= 'F') return 10 + (ch - 'A');
    return -1;
}

inline std::string percentDecode(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size()) {
            const int hi = hexNibble(s[i + 1]);
            const int lo = hexNibble(s[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
                continue;
            }
        }
        out.push_back(s[i]);
    }
    return out;
}

inline bool extractParamValue(const std::string& segment, const std::string& key, std::string& out) {
    const std::string prefix = key + "=";
    std::size_t pos = 0;
    while (pos <= segment.size()) {
        std::size_t amp = segment.find('&', pos);
        if (amp == std::string::npos) amp = segment.size();
        const std::size_t len = amp - pos;
        if (len > prefix.size() && segment.compare(pos, prefix.size(), prefix) == 0) {
            out = percentDecode(segment.substr(pos + prefix.size(), len - prefix.size()));
            return true;
        }
        if (amp == segment.size()) break;
        pos = amp + 1;
    }
    return false;
}

inline std::string stripTrailingSlash(std::string url) {
    while (!url.empty() && url.back() == '/') url.pop_back();
    return url;
}

} // namespace detail

inline std::string formatLevelLink(const std::string& levelJson,
                                   const std::string& baseUrl = kDefaultShareBaseUrl) {
    return detail::stripTrailingSlash(baseUrl) + "#level=" + encodeShare(levelJson);
}

inline std::string formatLevelLinkFromCode(const std::string& ddl1Code,
                                           const std::string& baseUrl = kDefaultShareBaseUrl) {
    return detail::stripTrailingSlash(baseUrl) + "#level=" + detail::trimWhitespace(ddl1Code);
}

inline std::string formatGhostLink(const std::string& ddg1Code,
                                   const std::string& baseUrl = kDefaultShareBaseUrl) {
    return detail::stripTrailingSlash(baseUrl) + "#ghost=" + detail::trimWhitespace(ddg1Code);
}

inline ParsedShareLink parseShareLink(const std::string& rawInput,
                                      const std::string& expectedLevelJson = {}) {
    ParsedShareLink res;
    if (rawInput.size() > kMaxShareLinkBytes) {
        res.error = "Share link exceeds maximum size.";
        return res;
    }

    const std::string trimmed = detail::trimWhitespace(rawInput);
    if (trimmed.empty()) {
        res.error = "Empty share link.";
        return res;
    }

    std::string token;
    ShareLinkKind hinted = ShareLinkKind::Invalid;

    if (trimmed.rfind("DDL1:", 0) == 0) {
        token = trimmed;
        hinted = ShareLinkKind::Level;
    } else if (trimmed.rfind("DDG1:", 0) == 0) {
        token = trimmed;
        hinted = ShareLinkKind::Ghost;
    } else {
        // Parse URL fragment (#level=... / #ghost=...) first, then query (?level=... / ?ghost=...).
        const std::size_t hashPos = trimmed.find('#');
        const std::size_t queryPos = trimmed.find('?');
        const std::string fragment = hashPos != std::string::npos ? trimmed.substr(hashPos + 1) : std::string{};
        const std::string query =
            (queryPos != std::string::npos && (hashPos == std::string::npos || queryPos < hashPos))
                ? trimmed.substr(queryPos + 1,
                                 (hashPos == std::string::npos ? trimmed.size() : hashPos) - queryPos - 1)
                : std::string{};

        if (detail::extractParamValue(fragment, "level", token) ||
            detail::extractParamValue(query, "level", token)) {
            hinted = ShareLinkKind::Level;
        } else if (detail::extractParamValue(fragment, "ghost", token) ||
                   detail::extractParamValue(query, "ghost", token)) {
            hinted = ShareLinkKind::Ghost;
        } else if (fragment.rfind("DDL1:", 0) == 0) {
            token = detail::percentDecode(fragment);
            hinted = ShareLinkKind::Level;
        } else if (fragment.rfind("DDG1:", 0) == 0) {
            token = detail::percentDecode(fragment);
            hinted = ShareLinkKind::Ghost;
        } else {
            res.error = "No DDL1 level or DDG1 ghost payload found in link.";
            return res;
        }
    }

    if (hinted == ShareLinkKind::Level) {
        const ShareImport imp = decodeShare(token);
        if (!imp.ok) {
            res.error = "Invalid or tampered DDL1 share payload.";
            return res;
        }
        if (imp.levelJson.size() > kMaxDecodedLevelBytes) {
            res.error = "Decoded level exceeds 1 MiB limit.";
            return res;
        }
        res.ok = true;
        res.kind = ShareLinkKind::Level;
        res.rawCode = token;
        res.code = imp.code;
        res.levelJson = imp.levelJson;
        return res;
    }

    GhostImport gimp;
    if (!expectedLevelJson.empty()) {
        gimp = decodeGhost(token, expectedLevelJson);
    } else {
        detail::ShareEnvelope env;
        if (detail::decodeEnvelope(token, ghostSharePrefix(), "DG-", env)) {
            detail::BinReader reader(env.payload);
            RunTrace trace;
            if (reader.readF64(trace.dt) && reader.readInputs(trace.inputs) && reader.eof()) {
                gimp = {true, std::move(env.levelCode), std::move(env.payloadCode), std::move(trace)};
            }
        }
    }
    if (!gimp.ok) {
        res.error = "Invalid or tampered DDG1 ghost payload.";
        return res;
    }
    res.ok = true;
    res.kind = ShareLinkKind::Ghost;
    res.rawCode = token;
    res.code = gimp.traceCode;
    res.ghost = gimp;
    return res;
}

} // namespace IKore::game
