package app.organicmaps.wear.ui

import app.organicmaps.wear.map.MapModel
import app.organicmaps.wear.map.MapRenderer
import app.organicmaps.wear.route.Course
import app.organicmaps.wear.route.Loop
import app.organicmaps.wear.route.LoopRequest
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.RouteType
import app.organicmaps.wear.route.RouterThread
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertSame
import org.junit.Assert.assertTrue
import org.junit.Test
import org.mockito.Mockito.mock
import org.mockito.Mockito.mockingDetails
import org.mockito.Mockito.`when`

class TrailsStateTest {
    private val router = mock(RouterThread::class.java)
    private val navigator = mock(Navigator::class.java)
    private val trails =
        TrailsState(navigator, router, mock(MapModel::class.java), mock(MapRenderer::class.java))
    private val request = LoopRequest(RouteType.PEDESTRIAN, 46.62, 14.3, 10_000.0, grade = 0, bearing = null)

    private fun cancelled() = mockingDetails(router).invocations.count { it.method.name == "cancel" }

    // The router's answer to the search begun as this one, by its order.
    @Suppress("UNCHECKED_CAST")
    private fun answer(number: Int, found: List<Loop>?) {
        val runs = mockingDetails(router).invocations.filter { it.method.name == "run" }
        (runs[number].arguments[1] as (List<Loop>?) -> Unit)(found)
    }

    @Test
    fun aSearchWithoutRoundTripsSaysSo() {
        trails.findLoops(request)
        assertEquals(0.0, trails.loopProgress)
        answer(0, emptyList())
        assertNull(trails.loopProgress)
        assertEquals(emptyList<Loop>(), trails.loops)
    }

    // The router answers a cancelled search with nothing found: "No round trip of this length here" would be untrue.
    @Test
    fun aStoppedSearchTellsNothing() {
        trails.findLoops(request)
        trails.cancelLoops()
        assertEquals(1, cancelled())
        assertNull(trails.loopProgress)
        answer(0, emptyList())
        assertNull(trails.loops)

        // Nor does it end the next one.
        trails.findLoops(request)
        trails.cancelLoops()
        trails.findLoops(request)
        answer(1, emptyList())
        assertEquals(0.0, trails.loopProgress)
        assertNull(trails.loops)
    }

    private fun roundTrip() = Loop(FloatArray(0), emptyList(), 9000.0, 100.0, 2, FloatArray(0))

    private fun planned(loop: Loop?, phase: Navigator.Phase = Navigator.Phase.PREVIEW) {
        `when`(navigator.phase).thenReturn(phase)
        `when`(navigator.course).thenReturn(loop?.let { Course.OfLoop(it) } ?: Course.Roads)
        trails.routeChanged()
    }

    @Test
    fun theFoundOnesAreKeptWithTheOnePlanned() {
        val found = listOf(roundTrip(), roundTrip())
        trails.findLoops(request)
        answer(0, found)
        assertNull(trails.chosenLoop)
        planned(found[1])
        assertSame(found[1], trails.chosenLoop)
        // Dropped, or changed to a route of its own.
        planned(null, Navigator.Phase.IDLE)
        assertSame(found[1], trails.chosenLoop)
        assertTrue(trails.isFound(found[1]))
        // Of an earlier search.
        planned(roundTrip())
        assertSame(found[1], trails.chosenLoop)
        assertFalse(trails.isFound(roundTrip()))
        assertFalse(trails.isFound(null))
        planned(found[0])
        assertSame(found[0], trails.chosenLoop)
        assertEquals(found, trails.loops)
    }

    @Test
    fun theFoundOnesGoWithAnotherSearchOrTheStart() {
        val found = listOf(roundTrip())
        trails.findLoops(request)
        answer(0, found)
        planned(found[0])
        planned(found[0], Navigator.Phase.NAVIGATING)
        assertNull(trails.loops)
        assertNull(trails.chosenLoop)
        trails.findLoops(request)
        answer(1, found)
        planned(found[0])
        trails.findLoops(request)
        assertNull(trails.loops)
        assertNull(trails.chosenLoop)
    }

    @Test
    fun onlyARunningSearchIsStopped() {
        trails.cancelLoops()
        assertEquals(0, cancelled())
    }
}
