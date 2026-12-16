package app.organicmaps.wear.ui

import app.organicmaps.wear.route.Sample
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class ChartDataTest {
    @Test
    fun averagesAroundEachPointAndKeepsTheEnd() {
        val points = listOf(0.0, 10.0, 20.0, 30.0).mapIndexed { i, y -> ChartPoint(i.toDouble(), y) }
        val smoothed = ChartData.smoothed(points, window = 2.0)
        assertEquals(listOf(5.0, 10.0, 20.0, 25.0), smoothed.map { it.y })
        // Two points are a line as they are.
        assertEquals(points.take(2), ChartData.smoothed(points.take(2), window = 2.0))
    }

    @Test
    fun aLongWorkoutIsDrawnByFewPoints() {
        val points = List(1_000) { ChartPoint(it.toDouble(), 7.0) }
        val smoothed = ChartData.smoothed(points, window = 30.0)
        assertTrue(smoothed.size <= 130)
        assertEquals(999.0, smoothed.last().x, 0.0)
        assertTrue(smoothed.all { it.y == 7.0 })
    }

    @Test
    fun speedsAreOverTheLastHalfMinute() {
        val samples = List(20) { Sample(it * 5.0, it * 10.0, null, null) }
        val speeds = ChartData.speeds(samples)
        assertEquals(19, speeds.size)
        assertTrue(speeds.all { it.y == 2.0 })
        // Samples of one moment, as of a pause, have no speed.
        assertTrue(ChartData.speeds(listOf(samples[0], samples[0])).isEmpty())
        assertTrue(ChartData.speeds(emptyList()).isEmpty())
    }
}
