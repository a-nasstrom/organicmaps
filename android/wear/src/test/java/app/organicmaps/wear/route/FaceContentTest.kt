package app.organicmaps.wear.route

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** What the watch face and the tile tell in each state, and when it is told anew. */
class FaceContentTest {
    private val minute = 60_000L
    private val now = 1_798_000_000_000L
    private val shown = FaceContent.Route("Kreuzbergl", now + 40 * minute, 0.2)

    @Test
    fun theArrivalOnARouteAndASignOtherwise() {
        assertEquals(FaceContent.Rest, FaceContent.of(Outing.None, now))
        val recording = Outing.Recording(RouteType.BICYCLE, 1200.0, 300.0, null)
        assertEquals(FaceContent.Recording(RouteType.BICYCLE), FaceContent.of(recording, now))
        val route = Outing.Route(RouteType.PEDESTRIAN, "Kreuzbergl", null, null, 600.0, null)
        assertEquals(FaceContent.Route("Kreuzbergl", now + 10 * minute, 0.0), FaceContent.of(route, now))
    }

    @Test
    fun onlyThePauseOfTheUserIsTold() {
        fun isPaused(by: Standing) = (
            FaceContent.of(
                Outing.Route(RouteType.BICYCLE, "", null, null, 600.0, by),
                now,
            ) as FaceContent.Route
            ).isPaused
        assertTrue(isPaused(Standing.PAUSED))
        assertFalse(isPaused(Standing.AUTO_PAUSED))
        assertFalse(isPaused(Standing.NO_POSITION))
    }

    @Test
    fun aStartAnEndAPauseAndAnotherRouteAtOnce() {
        val recording = FaceContent.Recording(RouteType.BICYCLE)
        assertTrue(shown.isDue(FaceContent.Rest, false))
        assertTrue(FaceContent.Rest.isDue(shown, false))
        assertTrue(recording.isDue(shown, false))
        assertTrue(shown.copy(name = "Lendkanal").isDue(shown, false))
        assertTrue(shown.copy(isPaused = true).isDue(shown, false))
        assertTrue(shown.isDue(shown.copy(isPaused = true), false))
        assertFalse(FaceContent.Rest.isDue(FaceContent.Rest, true))
        assertFalse(recording.isDue(recording, true))
    }

    @Test
    fun theArrivalByTwoMinutesWhenItIsTime() {
        fun later(minutes: Int) = shown.copy(arrivalMillis = shown.arrivalMillis + minutes * minute)
        assertFalse(later(1).isDue(shown, true))
        assertTrue(later(2).isDue(shown, true))
        assertTrue(later(-2).isDue(shown, true))
        assertFalse(later(20).isDue(shown, false))
        // It moves on all the time while the user stands.
        assertFalse(later(20).copy(isPaused = true).isDue(shown.copy(isPaused = true), true))
    }

    @Test
    fun theRingMovesWithASteadyArrival() {
        assertFalse(shown.copy(done = 0.24).isDue(shown, true))
        assertTrue(shown.copy(done = 0.26).isDue(shown, true))
        assertFalse(shown.copy(done = 0.26).isDue(shown, false))
    }
}
