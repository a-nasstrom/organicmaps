package app.organicmaps.routing

import org.junit.Assert.assertEquals
import org.junit.Test

class WatchRouteTest {
    @Test
    fun pointsWithinAMeterOfTheLineGo() {
        // The third point 5.6 m off the line between the ends; the second some 0.1 m off the way to it.
        val lats = doubleArrayOf(42.5, 42.500026, 42.50005, 42.5)
        val lons = doubleArrayOf(1.5, 1.501, 1.502, 1.503)
        assertEquals(listOf(0, 2, 3), WatchRoute.simplified(lats, lons))
    }

    @Test
    fun theEndsStayAndAStraightLineIsTwoPoints() {
        assertEquals(listOf(0, 3), WatchRoute.simplified(DoubleArray(4) { 42.5 }, DoubleArray(4) { 1.5 + it * 0.001 }))
        assertEquals(listOf(0, 1), WatchRoute.simplified(doubleArrayOf(42.5, 42.6), doubleArrayOf(1.5, 1.5)))
    }
}
