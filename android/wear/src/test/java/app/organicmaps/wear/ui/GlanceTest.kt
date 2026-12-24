package app.organicmaps.wear.ui

import app.organicmaps.wear.route.GuidanceStep
import app.organicmaps.wear.route.NavigationState
import app.organicmaps.wear.route.Notice
import app.organicmaps.wear.route.Turn
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

// The near rule is the core's (wearable::screen::IsTurnNear, navigation_screen_tests.cpp); here as it is, 200 m.
private val NEAR: (Double) -> Boolean = { it in 0.0..<200.0 }

/** When the dimmed screen is lit anew: what has to be seen at once, and the rest now and then. */
class GlanceTest {
    @Test
    fun farFromATurnTheDistanceChangesNowAndThen() {
        val shown = turn(meters = 800.0)
        assertFalse(turn(meters = 780.0).isDue(shown, millisSince = 1000, isNear = NEAR))
        assertTrue(turn(meters = 700.0).isDue(shown, millisSince = 10_000, isNear = NEAR))
        // Nothing new is never drawn.
        assertFalse(shown.isDue(shown, millisSince = 60_000, isNear = NEAR))
    }

    @Test
    fun nearATurnEachPositionShows() {
        assertTrue(turn(meters = 190.0).isDue(turn(meters = 205.0), millisSince = 1000, isNear = NEAR))
    }

    @Test
    fun aNewTurnOrStreetShowsAtOnce() {
        val shown = turn(meters = 800.0)
        assertTrue(turn(meters = 790.0, turn = Turn.LEFT).isDue(shown, millisSince = 0, isNear = NEAR))
        assertTrue(turn(meters = 790.0, street = "Avinguda Meritxell").isDue(shown, millisSince = 0, isNear = NEAR))
    }

    @Test
    fun aStateOfTheGuidanceShowsAtOnceAndSoDoesItsEnd() {
        val far = turn(meters = 800.0)
        val off = GlanceContent(GuidanceStep.OffRoute(60.0, -1.0), null)
        assertTrue(off.isDue(far, millisSince = 0, isNear = NEAR))
        assertTrue(GlanceContent(GuidanceStep.Rerouting, null).isDue(off, millisSince = 0, isNear = NEAR))
        assertTrue(far.isDue(off, millisSince = 0, isNear = NEAR))
    }

    @Test
    fun theLastTurnStaysUntilTheGuidanceIsSure() {
        assertFalse(GlanceContent(null, null).isDue(turn(meters = 50.0), millisSince = 20_000, isNear = NEAR))
    }

    @Test
    fun stillPixelsMoveEachMinute() {
        val first = Ambient(movesPixels = true)
        assertEquals(1, first.next().minute)
        assertTrue(first.next().movesPixels)
    }

    private fun turn(meters: Double, turn: Turn = Turn.RIGHT, street: String = "Camí Vell"): GlanceContent {
        val state =
            NavigationState(
                onRoute = true,
                isFinished = false,
                isStopReached = false,
                isWrongWay = false,
                isOffRoute = false,
                isOnApproach = false,
                notice = Notice.NONE,
                turn = turn,
                thenTurn = Turn.NONE,
                roundaboutExit = 0,
                metersToTurn = meters,
                metersLeft = 2000.0,
                secondsLeft = 1500.0,
                routeMetersLeft = 2000.0,
                completion = 0.1,
                snap = null,
                rejoinMeters = 0.0,
                rejoinCourse = -1.0,
                metersToRoute = null,
                nextStreet = street,
                voiceText = "",
            )
        return GlanceContent(GuidanceStep.NextTurn(state), state)
    }
}
