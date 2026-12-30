package app.organicmaps.wear.ui

import app.organicmaps.wear.map.MapModel
import app.organicmaps.wear.map.MapSettings
import app.organicmaps.wear.route.LoopClimb
import app.organicmaps.wear.route.LoopEnds
import app.organicmaps.wear.route.LoopRequest
import app.organicmaps.wear.route.LoopSettings
import app.organicmaps.wear.route.LoopSurface
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.RouteType
import app.organicmaps.wear.route.WantedEnds
import app.organicmaps.wear.route.loopEnds
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.mockito.Mockito.mock
import org.mockito.Mockito.mockingDetails
import org.mockito.Mockito.`when`

class LoopSearchTest {
    private val model = mock(MapModel::class.java)
    private val trails = mock(TrailsState::class.java)
    private val navigator = mock(Navigator::class.java).also { `when`(it.wantedEnds).thenReturn(WantedEnds()) }
    private val state =
        mock(AppState::class.java).also {
            `when`(it.model).thenReturn(model)
            `when`(it.trails).thenReturn(trails)
            `when`(it.navigator).thenReturn(navigator)
            `when`(it.settings).thenReturn(MapSettings())
        }
    private var asked = LoopSettings(RouteType.PEDESTRIAN, 10, LoopClimb.FLATTER, LoopSurface.TRAILS, side = 2)
    private val search = LoopSearch(state) { asked }

    private val requests: List<LoopRequest>
        get() =
            mockingDetails(trails).invocations.filter { it.method.name == "findLoops" }
                .map { it.arguments[0] as LoopRequest }

    @Test
    fun fromTheUserAsWished() {
        `when`(model.myPosition()).thenReturn(46.62 to 14.30)
        search.find()
        assertEquals(
            LoopRequest(RouteType.PEDESTRIAN, 46.62, 14.30, 10_000.0, LoopClimb.FLATTER, LoopSurface.TRAILS, 2),
            requests.single(),
        )
        `when`(state.settings).thenReturn(MapSettings(imperialUnits = true))
        search.find()
        assertEquals(16_093.44, requests.last().meters, 1e-6)
    }

    /** Without a position too. */
    @Test
    fun fromTheStartChosen() {
        val ends = LoopEnds(Navigator.Point("Station", 46.60, 14.20), Navigator.Point("Lake", 46.63, 14.32))
        navigator.loopEnds = ends
        search.find()
        assertFalse(search.isAskingForStart)
        assertEquals(46.60 to 14.20, requests.single().let { it.lat to it.lon })
        assertEquals(ends, requests.single().ends)
    }

    // Not from the middle of the map.
    @Test
    fun withoutAPositionItAsks() {
        search.find()
        assertTrue(search.isAskingForStart)
        assertTrue(requests.isEmpty())
        search.waitForUser()
        assertFalse(search.isAskingForStart)
        assertTrue(search.isWaitingForUser)
        search.userMoved()
        assertTrue(requests.isEmpty())
        `when`(model.myPosition()).thenReturn(46.62 to 14.30)
        search.userMoved()
        search.userMoved()
        assertEquals(1, requests.size)
        assertFalse(search.isWaitingForUser)
    }

    @Test
    fun aStoppedWaitDoesNotSearch() {
        search.waitForUser()
        search.stop()
        `when`(model.myPosition()).thenReturn(46.62 to 14.30)
        search.userMoved()
        assertTrue(requests.isEmpty())
    }
}
