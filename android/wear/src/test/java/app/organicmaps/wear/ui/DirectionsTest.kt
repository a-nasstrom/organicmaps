package app.organicmaps.wear.ui

import android.app.Application
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.ui.platform.LocalLayoutDirection
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.LayoutDirection
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.Robolectric
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import org.robolectric.shadows.ShadowLooper

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35], application = Application::class)
class DirectionsTest {
    private class Seen {
        var list: LayoutDirection? = null
        var map: LayoutDirection? = null
        var wordsOverMap: LayoutDirection? = null
        var line: TextAlign? = null
        var centered: TextAlign? = null
    }

    private fun look() = Seen().also { seen ->
        Robolectric.buildActivity(ComponentActivity::class.java).setup().get().setContent {
            seen.list = LocalLayoutDirection.current
            seen.line = lineAlign(TextStyle())
            seen.centered = lineAlign(TextStyle(textAlign = TextAlign.Center))
            MapDirection {
                seen.map = LocalLayoutDirection.current
                LanguageDirection { seen.wordsOverMap = LocalLayoutDirection.current }
            }
        }
        ShadowLooper.idleMainLooper()
    }

    // Only with supportsRtl in the manifest.
    @Test
    @Config(qualifiers = "ar")
    fun arabicTurnsTheListsAndNotTheMap() {
        val seen = look()
        assertEquals(LayoutDirection.Rtl, seen.list)
        assertEquals(LayoutDirection.Ltr, seen.map)
        assertEquals(LayoutDirection.Rtl, seen.wordsOverMap)
        assertEquals(TextAlign.Right, seen.line)
        assertEquals(TextAlign.Center, seen.centered)
    }

    @Test
    @Config(qualifiers = "ru")
    fun russianTurnsNothing() {
        val seen = look()
        assertEquals(LayoutDirection.Ltr, seen.list)
        assertEquals(LayoutDirection.Ltr, seen.map)
        assertEquals(LayoutDirection.Ltr, seen.wordsOverMap)
        assertEquals(TextAlign.Left, seen.line)
        assertEquals(TextAlign.Center, seen.centered)
    }

    @Test
    fun aLineIsReadByItsFirstLetter() {
        for (text in listOf(
            "Strandbad Klagenfurt",
            "Kreuzbergl مسار",
            "(2026) Kreuzbergl",
            "46.62620, 14.28500",
            "–",
            "",
        )) {
            assertFalse(text, isRtl(text))
        }
        for (text in listOf("شاطئ البحيرة", "مسار Kreuzbergl", "3.0 كم", "↗ 94 متر • 23 د", "טיול ארוך", "تاریخچه")) {
            assertTrue(text, isRtl(text))
        }
    }
}
