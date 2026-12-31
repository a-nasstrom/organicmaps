package app.organicmaps.wear.glance

import android.content.Context
import androidx.test.core.app.ApplicationProvider
import app.organicmaps.wear.R
import app.organicmaps.wear.core.RouterNative
import app.organicmaps.wear.route.FaceContent
import app.organicmaps.wear.route.RouteType
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.mockito.Mockito.mockStatic
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

/** The words of the watch face and the tile in each state. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35], instrumentedPackages = ["app.organicmaps.wear.core"])
class FaceTextsTest {
    private val context = ApplicationProvider.getApplicationContext<Context>()
    private val now = 1_798_000_000_000L
    private val route = FaceContent.Route("Kreuzbergl", now + 600_000, 0.4)

    private fun texts(content: FaceContent, days: Int = 0, time: String = "15:50") =
        mockStatic(RouterNative::class.java) { days }.use { FaceTexts.of(content, context, now) { time } }

    @Test
    fun theSignAloneAtRestAndWhileRecording() {
        val rest = texts(FaceContent.Rest)
        assertEquals(R.drawable.ic_map, rest.icon)
        assertEquals("", rest.short)
        assertEquals("Map", rest.shortOrWord)
        assertEquals("Map", rest.text)
        val ride = texts(FaceContent.Recording(RouteType.BICYCLE))
        assertEquals(R.drawable.ic_route_bicycle, ride.icon)
        assertEquals("", ride.short)
        assertNull(ride.title)
        assertEquals(context.getString(R.string.watch_workout), ride.description)
    }

    @Test
    fun theArrivalUnderTheNameOfTheFinish() {
        val texts = texts(route)
        assertEquals("15:50", texts.short)
        assertEquals("Kreuzbergl", texts.title)
        assertEquals("15:50", texts.text)
        assertEquals(0.4, texts.done, 0.0)
        assertTrue(texts.description, texts.description.startsWith("Kreuzbergl, ") && "15:50" in texts.description)
        assertNull(texts(route.copy(name = "")).title)
    }

    @Test
    fun anotherDayFitsSevenCharacters() {
        val texts = texts(route, days = 1, time = "12:50")
        assertEquals("12:50+1", texts.short)
        assertTrue(texts.short.length <= FaceTexts.SHORT_LENGTH)
        // Room for the day of the week in the wide one.
        assertTrue(texts.text, texts.text.endsWith(" 12:50") && '+' !in texts.text)
    }

    @Test
    fun aPauseInPlaceOfTheArrival() {
        val texts = texts(route.copy(isPaused = true))
        assertEquals(R.drawable.ic_pause, texts.icon)
        assertEquals("", texts.short)
        assertEquals("Kreuzbergl", texts.title)
        assertEquals(context.getString(R.string.watch_paused), texts.text)
        assertEquals(0.4, texts.done, 0.0)
        assertFalse("15:50" in texts.description)
    }

    @Test
    @Config(qualifiers = "de")
    fun aWordForASmallOneHasSixCharacters() {
        assertEquals("Karte", texts(FaceContent.Rest).shortOrWord)
        val paused = texts(route.copy(isPaused = true))
        assertEquals("Pausiert", paused.text)
        assertEquals("Pause", paused.shortOrWord)
        for (type in listOf(RouteType.PEDESTRIAN, RouteType.BICYCLE)) {
            assertEquals("REC", texts(FaceContent.Recording(type)).shortOrWord)
        }
    }

    @Test
    @Config(qualifiers = "sl")
    fun aWordTooLongForASmallOneIsNotCut() {
        assertTrue(context.getString(R.string.map).length > FaceTexts.SHORT_LENGTH)
        assertEquals("", texts(FaceContent.Rest).shortOrWord)
    }
}
