package app.organicmaps.wear.route

import app.organicmaps.wear.core.RouterNative
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.mockito.Mockito.mockStatic
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

/** What the watch face tells in each state, and when it is told anew. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35], instrumentedPackages = ["app.organicmaps.wear.core"])
class FaceContentTest {
    private val minute = 60_000L
    private val now = 1_798_000_000_000L
    private val shown = FaceContent.Route("Kreuzbergl", now + 40 * minute, 0.2)

    @Test
    fun theArrivalOnARouteAndASignOtherwise() {
        assertEquals(FaceContent.Rest, FaceContent.of(Outing.None, now))
        val recording = Outing.Recording(RouteType.BICYCLE, 1200.0, 300.0, null)
        assertEquals(FaceContent.Recording, FaceContent.of(recording, now))
        val route = Outing.Route(RouteType.PEDESTRIAN, "Kreuzbergl", null, null, 600.0, null)
        assertEquals(FaceContent.Route("Kreuzbergl", now + 10 * minute, 0.0), FaceContent.of(route, now))
    }

    @Test
    fun aStartAnEndAndAnotherRouteAtOnce() {
        assertTrue(shown.isDue(FaceContent.Rest, 0))
        assertTrue(FaceContent.Rest.isDue(shown, 0))
        assertTrue(FaceContent.Recording.isDue(shown, 0))
        assertTrue(shown.copy(name = "Lendkanal").isDue(shown, 0))
        assertFalse(FaceContent.Rest.isDue(FaceContent.Rest, 60 * minute))
        assertFalse(FaceContent.Recording.isDue(FaceContent.Recording, 60 * minute))
    }

    @Test
    fun theArrivalByTwoMinutesOnceInFive() {
        fun later(minutes: Int) = shown.copy(arrivalMillis = shown.arrivalMillis + minutes * minute)
        assertFalse(later(1).isDue(shown, 60 * minute))
        assertTrue(later(2).isDue(shown, 5 * minute))
        assertTrue(later(-2).isDue(shown, 5 * minute))
        assertFalse(later(20).isDue(shown, 4 * minute))
    }

    @Test
    fun theRingMovesWithASteadyArrival() {
        assertFalse(shown.copy(done = 0.24).isDue(shown, 60 * minute))
        assertTrue(shown.copy(done = 0.26).isDue(shown, 5 * minute))
    }

    @Test
    fun theArrivalFitsSevenCharacters() {
        for ((time, days, text) in listOf(Triple("15:50", 0, "15:50"), Triple("12:50", 1, "12:50+1"))) {
            mockStatic(RouterNative::class.java) { days }.use {
                val arrival = shown.arrival(now) { time }
                assertEquals(text, arrival)
                assertTrue(arrival.length <= 7)
            }
        }
    }
}
