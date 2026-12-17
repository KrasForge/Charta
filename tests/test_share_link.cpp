#include "game/ShareLink.h"

#include <cstdio>
#include <string>

using namespace IKore::game;

static int g_failures = 0;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                            \
            ++g_failures;                                                                          \
        }                                                                                          \
    } while (0)

int main() {
    const std::string levelJson =
        "{\"format\":\"doodle-level\",\"version\":1,\"walls\":[],\"symbols\":[{\"type\":\"player\",\"x\":0,\"z\":0,\"yaw\":0},{\"type\":\"exit\",\"x\":2,\"z\":0,\"yaw\":0}]}";

    // 1. Canonical HTTPS level link round-trip.
    {
        const std::string url = formatLevelLink(levelJson);
        CHECK(url.rfind("https://charta.app/play#level=DDL1:", 0) == 0);
        const ParsedShareLink parsed = parseShareLink(url);
        CHECK(parsed.ok);
        CHECK(parsed.kind == ShareLinkKind::Level);
        CHECK(parsed.levelJson == levelJson);
        CHECK(parsed.code == shareCodeFor(levelJson));
    }

    // 2. Custom charta:// scheme, query parameter, percent-encoding, and raw DDL1 fallback.
    {
        const std::string code = encodeShare(levelJson);
        const ParsedShareLink custom = parseShareLink("charta://play#level=" + code);
        CHECK(custom.ok && custom.kind == ShareLinkKind::Level && custom.levelJson == levelJson);

        const ParsedShareLink query = parseShareLink("https://charta.app/play?utm=test&level=" + code);
        CHECK(query.ok && query.kind == ShareLinkKind::Level && query.levelJson == levelJson);

        const ParsedShareLink raw = parseShareLink("  " + code + "\n");
        CHECK(raw.ok && raw.kind == ShareLinkKind::Level && raw.levelJson == levelJson);

        std::string encodedColon = code;
        const std::size_t c1 = encodedColon.find(':');
        if (c1 != std::string::npos) encodedColon.replace(c1, 1, "%3A");
        const ParsedShareLink pct = parseShareLink("https://charta.app/play#level=" + encodedColon);
        CHECK(pct.ok && pct.levelJson == levelJson);
    }

    // 3. Ghost replay (DDG1) link round-trip.
    {
        RunTrace trace;
        trace.dt = 1.0 / 60.0;
        trace.inputs = {{1.0f, 0.0f}, {0.0f, -1.0f}};
        const std::string ghostCode = encodeGhost(levelJson, trace);
        const std::string url = formatGhostLink(ghostCode);
        CHECK(url.rfind("https://charta.app/play#ghost=DDG1:", 0) == 0);
        const ParsedShareLink parsed = parseShareLink(url);
        CHECK(parsed.ok);
        CHECK(parsed.kind == ShareLinkKind::Ghost);
        CHECK(parsed.ghost.levelCode == shareCodeFor(levelJson));
        CHECK(parsed.ghost.trace.inputs.size() == 2);
        const ParsedShareLink checked = parseShareLink(url, levelJson);
        CHECK(checked.ok && checked.ghost.trace.inputs.size() == 2);
        CHECK(!parseShareLink(url, "{}").ok);
    }

    // 4. Tampered, malformed, and oversized links are rejected cleanly.
    {
        std::string badUrl = formatLevelLink(levelJson);
        badUrl.back() = (badUrl.back() == 'A') ? 'B' : 'A';
        CHECK(!parseShareLink(badUrl).ok);
        CHECK(!parseShareLink("").ok);
        CHECK(!parseShareLink("https://charta.app/play#unrelated=123").ok);

        const std::string huge(kMaxShareLinkBytes + 16, 'A');
        CHECK(!parseShareLink("https://charta.app/play#level=" + huge).ok);
    }

    if (g_failures == 0) {
        std::printf("test_share_link: all checks passed\n");
        return 0;
    }
    std::printf("test_share_link: %d check(s) failed\n", g_failures);
    return 1;
}
