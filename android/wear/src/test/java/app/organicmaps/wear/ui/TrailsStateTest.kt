package app.organicmaps.wear.ui

import app.organicmaps.wear.map.MapModel
import app.organicmaps.wear.map.MapRenderer
import app.organicmaps.wear.route.Loop
import app.organicmaps.wear.route.LoopRequest
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.RouteType
import app.organicmaps.wear.route.RouterThread
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test
import org.mockito.Mockito.mock
import org.mockito.Mockito.mockingDetails

class TrailsStateTest {
    private val router = mock(RouterThread::class.java)
    private val trails =
        TrailsState(mock(Navigator::class.java), router, mock(MapModel::class.java), mock(MapRenderer::class.java))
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

    @Test
    fun onlyARunningSearchIsStopped() {
        trails.cancelLoops()
        assertEquals(0, cancelled())
    }
}
