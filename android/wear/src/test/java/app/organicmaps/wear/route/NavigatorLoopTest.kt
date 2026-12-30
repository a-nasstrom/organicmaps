package app.organicmaps.wear.route

import android.content.Context
import androidx.test.core.app.ApplicationProvider
import app.organicmaps.wear.map.MapModel
import app.organicmaps.wear.map.MapRenderer
import app.organicmaps.wear.ui.ScreenLists.PlaceAction
import app.organicmaps.wear.ui.wantedAction
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test
import org.junit.runner.RunWith
import org.mockito.Mockito.mock
import org.mockito.Mockito.`when`
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

/** The points of a round trip to look for, and the start of one found. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class NavigatorLoopTest {
    private val model = mock(MapModel::class.java).also { `when`(it.myPosition()).thenReturn(46.62 to 14.30) }
    private val navigator =
        Navigator(
            ApplicationProvider.getApplicationContext<Context>(),
            mock(MapRenderer::class.java),
            model,
            mock(TurnTaps::class.java),
            mock(VoiceGuide::class.java),
            mock(Workout::class.java).also { `when`(it.way).thenReturn(WayDone()) },
        )
    private val island = Navigator.Point("Island", 46.60, 14.20)
    private val lake = Navigator.Point("Lake", 46.63, 14.32)

    @Test
    fun theEndsOfARoundTripToLookFor() {
        navigator.wantedEnd = RouteEnd.LOOP_START
        assertEquals(PlaceAction.ROUTE_FROM, navigator.wantedAction)
        assertEquals(Navigator.PointKind.START, navigator.wantedPoint)
        navigator.setEnd(RouteEnd.LOOP_START, EndChoice.ON_MAP, island)
        assertNull(navigator.wantedEnd)

        navigator.wantedEnd = RouteEnd.LOOP_TOWARDS
        assertEquals(PlaceAction.ROUTE_TO, navigator.wantedAction)
        assertEquals(Navigator.PointKind.FINISH, navigator.wantedPoint)
        assertEquals(46.60 to 14.20, navigator.wayFrom)
        navigator.setEnd(RouteEnd.LOOP_TOWARDS, EndChoice.ON_MAP, lake)
        assertEquals(LoopEnds(island, lake), navigator.loopEnds)
        // No route by them.
        assertEquals(Navigator.Phase.IDLE, navigator.phase)
        assertNull(navigator.startPoint)

        navigator.setEnd(RouteEnd.LOOP_START, EndChoice.MY_LOCATION)
        assertEquals(LoopEnds(null, lake), navigator.loopEnds)
    }

    private fun follow(ends: LoopEnds) {
        val loop = Loop(floatArrayOf(46.63f, 14.32f), listOf("Hill"), 9000.0, 100.0, 2, FloatArray(0))
        navigator.follow(loop, LoopRequest(RouteType.BICYCLE, 46.62, 14.30, 9000.0, ends = ends), "Round trip")
    }

    /** Though the user is there now: the way there is the approach, the late one too. */
    @Test
    fun aStartChosenStaysTheStart() {
        follow(LoopEnds(start = Navigator.Point("Station", 46.62, 14.30)))
        assertEquals("Station", navigator.startPoint?.name)
        assertEquals(46.62 to 14.30, navigator.startPoint?.let { it.lat to it.lon })
        assertEquals("Round trip", navigator.destination?.name)
        follow(LoopEnds(towards = lake))
        assertNull(navigator.startPoint)
    }
}
