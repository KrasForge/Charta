package com.ikore.doodlebound

import android.content.Context
import android.content.Intent
import android.net.Uri
import android.view.View
import android.view.ViewGroup
import android.widget.Button
import android.widget.TextView
import androidx.test.core.app.ActivityScenario
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class DeepLinkAndImportJourneyTest {

    private fun validLevelShareCode(): String {
        val draft = LevelDraft(name = "DeepLinkJourney").apply {
            walls.add(mutableListOf(Point2(-4f, -4f), Point2(4f, -4f), Point2(4f, 4f), Point2(-4f, 4f), Point2(-4f, -4f)))
            marks.add(Mark("player", -2f, 0f))
            marks.add(Mark("coin", 0f, 0f))
            marks.add(Mark("exit", 2f, 0f))
        }
        return LevelShareCodec.encode(draft.toJson())
    }

    private fun markIntroSeen(): Context {
        val context = InstrumentationRegistry.getInstrumentation().targetContext
        context.getSharedPreferences("settings", Context.MODE_PRIVATE)
            .edit().putBoolean("introSeen", true).remove("runCheckpoint").commit()
        return context
    }

    @Test
    fun httpsDeepLinkOpensReviewAndPlaysEndToEnd() {
        val context = markIntroSeen()
        val link = ShareLinkCodec.formatLevelLink(validLevelShareCode())
        val launchIntent = Intent(Intent.ACTION_VIEW, Uri.parse(link)).apply {
            setClass(context, MainActivity::class.java)
        }

        ActivityScenario.launch<MainActivity>(launchIntent).use { scenario ->
            scenario.onActivity { activity ->
                assertNotNull("HTTPS deep link did not open Review screen", findText(activity.rootView, "Review your dungeon"))
                val play = findButton(activity.rootView, "Play")
                assertNotNull("Review screen missing Play action", play)
                play!!.performClick()
                assertNotNull("Play did not enter gameplay HUD", findButton(activity.rootView, "Pause"))
                assertEquals(View.VISIBLE, activity.gameView.visibility)
                assertTrue("Native session invalid after deep-link launch", NativeBridge.status(activity.nativeHandle) in 0..2)
                findButton(activity.rootView, "Pause")!!.performClick()
            }
        }
    }

    @Test
    fun customSchemeDeepLinkOpensReviewScreen() {
        val context = markIntroSeen()
        val link = "charta://play#level=${validLevelShareCode()}"
        val launchIntent = Intent(Intent.ACTION_VIEW, Uri.parse(link)).apply {
            setClass(context, MainActivity::class.java)
        }

        ActivityScenario.launch<MainActivity>(launchIntent).use { scenario ->
            scenario.onActivity { activity ->
                assertNotNull("charta:// deep link did not open Review screen", findText(activity.rootView, "Review your dungeon"))
                assertNotNull(findButton(activity.rootView, "Play"))
            }
        }
    }

    @Test
    fun tamperedAndOversizedDeepLinksRecoverGracefully() {
        markIntroSeen()
        val good = validLevelShareCode()
        val tampered = good.replaceRange(5, 6, if (good[5] == 'A') "B" else "A")

        ActivityScenario.launch(MainActivity::class.java).use { scenario ->
            scenario.onActivity { activity ->
                val tamperedIntent = Intent(Intent.ACTION_VIEW, Uri.parse(ShareLinkCodec.formatLevelLink(tampered)))
                assertFalse("Tampered DDL1 deep link should fail gracefully", DemoUi.handleDeepLinkIntent(tamperedIntent))
                assertNotNull("Tampered deep link did not stay on Home", findText(activity.rootView, "Doodlebound"))

                val unrelatedIntent = Intent(Intent.ACTION_VIEW, Uri.parse("https://charta.app/play#unrelated=1"))
                assertFalse("Unrelated link should be rejected", DemoUi.handleDeepLinkIntent(unrelatedIntent))
                assertNotNull("Unrelated link broke Home screen", findText(activity.rootView, "Doodlebound"))
            }
        }
    }

    @Test
    fun fullPlayPauseResumeHomeJourney() {
        markIntroSeen()
        ActivityScenario.launch(MainActivity::class.java).use { scenario ->
            scenario.onActivity { activity ->
                findButton(activity.rootView, "Play levels")!!.performClick()
                findButton(activity.rootView, "1. First steps")!!.performClick()
                assertNotNull(findButton(activity.rootView, "Pause"))
                assertEquals(View.VISIBLE, activity.gameView.visibility)

                findButton(activity.rootView, "Pause")!!.performClick()
                assertNotNull("Pause menu did not open", findButton(activity.rootView, "Resume"))

                findButton(activity.rootView, "Resume")!!.performClick()
                assertNotNull("Resume did not return to gameplay HUD", findButton(activity.rootView, "Pause"))

                findButton(activity.rootView, "Pause")!!.performClick()
                findButton(activity.rootView, "Home")!!.performClick()
                assertNotNull("Home button did not return to Home", findText(activity.rootView, "Doodlebound"))
            }
        }
    }

    private fun findButton(view: View, label: String): Button? {
        if (view is Button && view.text.toString() == label) return view
        if (view is ViewGroup) for (i in 0 until view.childCount) {
            findButton(view.getChildAt(i), label)?.let { return it }
        }
        return null
    }

    private fun findText(view: View, label: String): TextView? {
        if (view is TextView && view.text.toString() == label) return view
        if (view is ViewGroup) for (i in 0 until view.childCount) {
            findText(view.getChildAt(i), label)?.let { return it }
        }
        return null
    }
}
