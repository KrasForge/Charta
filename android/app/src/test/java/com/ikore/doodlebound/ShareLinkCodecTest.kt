package com.ikore.doodlebound

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Test

class ShareLinkCodecTest {
    private val sampleCode = "DDL1:DD-43ZN6STG8X615:eyJmb3JtYXQiOiJkb29kbGUtbGV2ZWwiLCJ2ZXJzaW9uIjoxfQ"
    private val sampleGhost = "DDG1:DD-43ZN6STG8X615:DG-0000000000000:AAAA"

    @Test
    fun formatAndExtractCanonicalHttpsLevelLink() {
        val link = ShareLinkCodec.formatLevelLink(sampleCode)
        assertEquals("https://charta.app/play#level=$sampleCode", link)
        val parsed = ShareLinkCodec.extract(link)
        assertNotNull(parsed)
        assertEquals(ShareLinkCodec.Kind.LEVEL, parsed!!.kind)
        assertEquals(sampleCode, parsed.code)
    }

    @Test
    fun extractCustomSchemeQueryAndGhostLink() {
        val custom = ShareLinkCodec.extract("charta://play#level=$sampleCode")
        assertEquals(ShareLinkCodec.ExtractedShare(ShareLinkCodec.Kind.LEVEL, sampleCode), custom)

        val query = ShareLinkCodec.extract("https://charta.app/play?src=web&level=$sampleCode")
        assertEquals(ShareLinkCodec.ExtractedShare(ShareLinkCodec.Kind.LEVEL, sampleCode), query)

        val ghost = ShareLinkCodec.extract(ShareLinkCodec.formatGhostLink(sampleGhost))
        assertEquals(ShareLinkCodec.ExtractedShare(ShareLinkCodec.Kind.GHOST, sampleGhost), ghost)
    }

    @Test
    fun rejectInvalidAndOversizedLinks() {
        assertNull(ShareLinkCodec.extract(null))
        assertNull(ShareLinkCodec.extract(""))
        assertNull(ShareLinkCodec.extract("https://charta.app/play#other=1"))
        val huge = "https://charta.app/play#level=" + "A".repeat(ShareLinkCodec.MAX_LINK_LENGTH + 10)
        assertNull(ShareLinkCodec.extract(huge))
    }
}
