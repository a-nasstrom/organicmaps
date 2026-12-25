package app.organicmaps.wear.map

import app.organicmaps.wear.route.Navigator
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class PointPickingTest {
    // The map under the mark on a clock of its own: it answers at once, unless its answers are held.
    private class FakeMap : PointPicking.Host {
        override var now = 1000L
        override val stepMs = 150L
        override var isMapMoving = false
        var under: PickedPoint? = null
        var isUnderMark = false
        var holdsAnswers = false
        val held = mutableListOf<() -> Unit>()
        val askedAt = mutableListOf<Long>()
        var askedStops = emptyList<Navigator.Point>()
        val slidTo = mutableListOf<PickedPoint>()
        var changes = 0
        private val posted = mutableListOf<Pair<Long, Runnable>>()

        val isIdle: Boolean get() = posted.isEmpty()

        override fun post(action: Runnable, delayMs: Long) {
            posted.add(now + delayMs to action)
        }

        override fun cancel(action: Runnable) {
            posted.removeAll { it.second === action }
        }

        override fun ask(stops: List<Navigator.Point>, onPicked: (PickedPoint?) -> Unit) {
            askedAt += now
            askedStops = stops
            val answer = under
            if (holdsAnswers) held += { onPicked(answer) } else onPicked(answer)
        }

        override fun isUnderMark(point: PickedPoint) = isUnderMark

        override fun slideUnderMark(point: PickedPoint) {
            slidTo += point
        }

        override fun pickedChanged() {
            ++changes
        }

        fun run(millis: Long) {
            val end = now + millis
            while (true) {
                val next = posted.filter { it.first <= end }.minByOrNull { it.first } ?: break
                posted.remove(next)
                now = maxOf(now, next.first)
                next.second.run()
            }
            now = end
        }
    }

    private val map = FakeMap()
    private val picking = PointPicking(map)

    private fun point(kind: PickedPoint.Kind, name: String = "") =
        PickedPoint(kind, name, 46.6, 14.3, "120 m", isObject = kind == PickedPoint.Kind.PLACE)

    private fun start() {
        picking.start(returnsToPosition = false)
        picking.setCamera(46.6, 14.3, 15.0)
    }

    @Test
    fun whileTheMapMovesItIsAskedAtTheRateAndDoesNotSlide() {
        map.under = point(PickedPoint.Kind.JUNCTION)
        start()
        repeat(59) {
            picking.setCamera(46.6 + it * 1e-5, 14.3, 15.0)
            map.run(10)
        }
        assertTrue(map.askedAt.zipWithNext().all { (first, second) -> second - first >= 150 })
        assertEquals(4, map.askedAt.size)
        assertEquals(map.under, picking.picked)
        assertTrue(map.slidTo.isEmpty())
    }

    @Test
    fun onceTheMapStandsItSlidesToTheTargetOnce() {
        map.under = point(PickedPoint.Kind.PLACE, "Hut")
        start()
        map.run(190)
        assertTrue(map.slidTo.isEmpty())
        map.run(20)
        assertEquals(listOf(map.under), map.slidTo)
        // The slide moved the map; under the mark it stays.
        map.isUnderMark = true
        picking.setCamera(46.7, 14.3, 15.0)
        map.run(1000)
        assertEquals(1, map.slidTo.size)
        assertTrue(map.isIdle)
    }

    @Test
    fun aPointWithNothingNearIsNotSlidTo() {
        map.under = point(PickedPoint.Kind.POINT)
        start()
        map.run(1000)
        assertEquals(map.under, picking.picked)
        assertTrue(map.slidTo.isEmpty())
    }

    @Test
    fun aFingerHoldingTheMapKeepsItFromSliding() {
        map.under = point(PickedPoint.Kind.PLACE)
        map.isMapMoving = true
        start()
        map.run(2000)
        assertTrue(map.slidTo.isEmpty())
        map.isMapMoving = false
        picking.moved()
        map.run(250)
        assertEquals(1, map.slidTo.size)
    }

    @Test
    fun anAnswerFromBeforeAMoveDoesNotSlide() {
        map.under = point(PickedPoint.Kind.PLACE)
        start()
        map.run(150)
        map.holdsAnswers = true
        map.run(60)
        picking.setCamera(46.7, 14.3, 15.0)
        map.held.forEach { it() }
        assertTrue(map.slidTo.isEmpty())
    }

    @Test
    fun aStopPassedMeanwhileIsNotAskedFor() {
        var stops = listOf(Navigator.Point("Hut", 46.6, 14.3))
        picking.stops = { stops }
        start()
        map.run(1000)
        assertEquals(stops, map.askedStops)
        stops = emptyList()
        picking.refresh()
        map.run(1000)
        assertTrue(map.askedStops.isEmpty())
    }

    @Test
    fun aNewFrameOrPositionAsksAgainWithTheMapStanding() {
        map.under = point(PickedPoint.Kind.POINT)
        start()
        map.run(1000)
        val asked = map.askedAt.size
        picking.refresh()
        map.run(1000)
        assertTrue(map.askedAt.size > asked)
        // The same answer draws nothing anew.
        assertEquals(1, map.changes)
        assertTrue(map.isIdle)
    }

    @Test
    fun overItAsksNothingAndForgetsLateAnswers() {
        map.under = point(PickedPoint.Kind.PLACE)
        map.holdsAnswers = true
        start()
        map.run(10)
        picking.end()
        assertFalse(picking.isActive)
        assertTrue(map.isIdle)
        picking.start(returnsToPosition = true)
        map.held.forEach { it() }
        assertNull(picking.picked)
        assertTrue(picking.returnsToPosition)
        picking.end()
        picking.moved()
        picking.refresh()
        assertTrue(map.isIdle)
    }

    @Test
    fun beforeTheMapIsDrawnNothingIsPicked() {
        start()
        map.run(1000)
        assertNull(picking.picked)
        map.under = point(PickedPoint.Kind.POINT)
        picking.refresh()
        map.run(10)
        assertEquals(map.under, picking.picked)
    }
}
