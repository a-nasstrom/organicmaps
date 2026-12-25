package app.organicmaps.wear.ui

import app.organicmaps.wear.map.DirectionTarget
import app.organicmaps.wear.map.MapDirection
import app.organicmaps.wear.route.Navigator
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class DirectionStateTest {
    // The core's point: reached once at its latitude, so many degrees away.
    private class FakePoint(override var target: Pair<Double, Double>? = null) : DirectionTarget {
        override var name = ""
        var unit = "m"
        private var isTold = false

        override fun set(lat: Double, lon: Double, name: String) {
            target = lat to lon
            this.name = name
            isTold = false
        }

        override fun clear() {
            target = null
        }

        override fun isReached(lat: Double, lon: Double): Boolean {
            val isReached = !isTold && lat == target?.first
            isTold = isTold || isReached
            return isReached
        }

        override fun distance(lat: Double, lon: Double) = "${checkNotNull(target).first - lat} $unit"
    }

    private class FakeHost : DirectionState.Host {
        override var position: Pair<Double, Double>? = null
        val drawings = mutableListOf<MapDirection?>()
        var taps = 0
        var pending: Runnable? = null

        override fun draw(direction: MapDirection?) {
            drawings += direction
        }

        override fun tapReached() {
            ++taps
        }

        override fun post(action: Runnable, delayMs: Long) {
            assertEquals(DirectionState.REACHED_MS, delayMs)
            pending = action
        }

        override fun cancel(action: Runnable) {
            pending = null
        }
    }

    private val point = FakePoint()
    private val host = FakeHost()
    private val direction = DirectionState(point, host)

    private fun goTo(lat: Double) {
        host.position = lat to LON
        direction.onPosition(lat, LON)
    }

    @Test
    fun theDistanceComesWithThePosition() {
        direction.show(3.0, LON, "Hut")
        assertTrue(direction.isSet)
        assertEquals(MapDirection(3.0, LON, "Hut", ""), host.drawings.last())
        goTo(1.0)
        assertEquals(MapDirection(3.0, LON, "Hut", "2.0 m"), host.drawings.last())
    }

    @Test
    fun nothingIsDrawnAgainWhenNothingMoved() {
        goTo(1.0)
        assertEquals(0, host.drawings.size)
        direction.show(3.0, LON, "Hut")
        repeat(3) { goTo(1.0) }
        assertEquals(1, host.drawings.size)
        point.unit = "ft"
        direction.update()
        assertEquals("2.0 ft", host.drawings.last()?.distance)
        assertEquals(2, host.drawings.size)
    }

    @Test
    fun theReachedPointIsToldOnceAndStays() {
        direction.show(3.0, LON, "Hut")
        repeat(2) { goTo(3.0) }
        assertEquals(1, host.taps)
        assertTrue(direction.isReached)
        checkNotNull(host.pending).run()
        assertFalse(direction.isReached)
        assertTrue(direction.isSet)
    }

    @Test
    fun anotherPointEndsTheNotice() {
        direction.show(3.0, LON, "Hut")
        goTo(3.0)
        direction.show(5.0, LON, "Spring")
        assertFalse(direction.isReached)
        assertNull(host.pending)
        assertEquals(5.0, host.drawings.last()?.lat)
        goTo(5.0)
        assertEquals(2, host.taps)
    }

    @Test
    fun aPlannedRouteHidesItAndAStartedOneClearsIt() {
        direction.show(3.0, LON, "Hut")
        direction.routeChanged(Navigator.Phase.BUILDING)
        assertNull(host.drawings.last())
        direction.routeChanged(Navigator.Phase.PREVIEW)
        goTo(1.0)
        assertNull(host.drawings.last())
        // Not started.
        direction.routeChanged(Navigator.Phase.IDLE)
        assertEquals("2.0 m", host.drawings.last()?.distance)

        direction.routeChanged(Navigator.Phase.PREVIEW)
        direction.routeChanged(Navigator.Phase.NAVIGATING)
        assertFalse(direction.isSet)
        direction.routeChanged(Navigator.Phase.IDLE)
        assertNull(host.drawings.last())
    }

    @Test
    fun itIsThereAfterARestart() {
        val restored = DirectionState(FakePoint(3.0 to LON), host)
        assertTrue(restored.isSet)
        restored.update()
        assertEquals(3.0, host.drawings.last()?.lat)
        restored.clear()
        assertFalse(restored.isSet)
        assertNull(host.drawings.last())
    }

    private companion object {
        const val LON = 14.0
    }
}
