package com.ikore.doodlebound

import java.net.URLDecoder

/**
 * Canonical cross-platform deep-link codec matching src/game/ShareLink.h and web/wire_codec.mjs.
 * Supports https://charta.app/play#level=DDL1:..., charta://play#level=DDL1:...,
 * #ghost=DDG1:..., query parameters, and raw DDL1:/DDG1: payloads.
 */
internal object ShareLinkCodec {
    const val DEFAULT_BASE_URL = "https://charta.app/play"
    const val MAX_LINK_LENGTH = LevelDraft.MAX_JSON_BYTES * 2

    enum class Kind { LEVEL, GHOST }

    data class ExtractedShare(val kind: Kind, val code: String)

    fun formatLevelLink(ddl1Code: String, baseUrl: String = DEFAULT_BASE_URL): String =
        "${baseUrl.trimEnd('/')}#level=${ddl1Code.trim()}"

    fun formatGhostLink(ddg1Code: String, baseUrl: String = DEFAULT_BASE_URL): String =
        "${baseUrl.trimEnd('/')}#ghost=${ddg1Code.trim()}"

    fun extract(rawInput: String?): ExtractedShare? {
        if (rawInput == null || rawInput.length > MAX_LINK_LENGTH) return null
        val trimmed = rawInput.trim()
        if (trimmed.isEmpty()) return null
        if (trimmed.startsWith("DDL1:")) return ExtractedShare(Kind.LEVEL, trimmed)
        if (trimmed.startsWith("DDG1:")) return ExtractedShare(Kind.GHOST, trimmed)

        val hashIdx = trimmed.indexOf('#')
        val queryIdx = trimmed.indexOf('?')
        val fragment = if (hashIdx >= 0) trimmed.substring(hashIdx + 1) else ""
        val query = if (queryIdx >= 0 && (hashIdx < 0 || queryIdx < hashIdx)) {
            val end = if (hashIdx >= 0) hashIdx else trimmed.length
            trimmed.substring(queryIdx + 1, end)
        } else ""

        extractParam(fragment, "level")?.let { return ExtractedShare(Kind.LEVEL, it) }
        extractParam(query, "level")?.let { return ExtractedShare(Kind.LEVEL, it) }
        extractParam(fragment, "ghost")?.let { return ExtractedShare(Kind.GHOST, it) }
        extractParam(query, "ghost")?.let { return ExtractedShare(Kind.GHOST, it) }

        val decodedFrag = percentDecode(fragment)
        if (decodedFrag.startsWith("DDL1:")) return ExtractedShare(Kind.LEVEL, decodedFrag)
        if (decodedFrag.startsWith("DDG1:")) return ExtractedShare(Kind.GHOST, decodedFrag)
        return null
    }

    private fun extractParam(segment: String, key: String): String? {
        if (segment.isEmpty()) return null
        val prefix = "$key="
        for (part in segment.split('&')) {
            if (part.startsWith(prefix) && part.length > prefix.length) {
                return percentDecode(part.substring(prefix.length))
            }
        }
        return null
    }

    private fun percentDecode(value: String): String =
        try { URLDecoder.decode(value.replace("+", "%2B"), Charsets.UTF_8.name()) }
        catch (_: Exception) { value }
}
