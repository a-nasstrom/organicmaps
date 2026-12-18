package app.organicmaps.wear.route

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class WorkoutClockTest {
    @Test
    fun theTimeStandsWhilePaused() {
        val clock = WorkoutClock(startedAt = 10_000)
        assertEquals(5.0, clock.seconds(15_000), 0.0)
        clock.pause(15_000)
        // Told twice, the first moment counts.
        clock.pause(18_000)
        assertEquals(5.0, clock.seconds(60_000), 0.0)
        clock.resume(60_000)
        assertEquals(6.0, clock.seconds(61_000), 0.0)
        // Not paused: nothing to go on from.
        clock.resume(90_000)
        assertEquals(35.0, clock.seconds(90_000), 0.0)
        clock.pause(90_000)
        clock.resume(100_000)
        assertEquals(36.0, clock.seconds(101_000), 0.0)
        // Since the start, for the health data.
        assertEquals(listOf(5_000L to 50_000L, 80_000L to 90_000L), clock.pauses)
    }

    /** By a position from before the start no time is lost after it. */
    @Test
    fun aPauseBeginsWithTheWorkoutAtTheEarliest() {
        val clock = WorkoutClock(startedAt = 100_000)
        clock.pause(40_000)
        assertEquals(0.0, clock.seconds(103_000), 0.0)
        clock.resume(105_000)
        assertEquals(10.0, clock.seconds(115_000), 0.0)
        assertEquals(listOf(0L to 5_000L), clock.pauses)
    }

    /** The layout of MetricsNative_nativeAnalysis. */
    @Test
    fun readsTheAnalysis() {
        val unknown = Double.NaN
        val values =
            doubleArrayOf(1.0, 2.0, 3.0, 4.0, 5.0, 600.0, 200.0, 2.5, 1012.0, 1067.0, 1.0) +
                doubleArrayOf(1000.0, 700.0, 110.0) + doubleArrayOf(1000.0, 650.0, unknown) +
                doubleArrayOf(300.0, 220.0, 120.0)
        val analysis = WorkoutAnalysis.read(values)
        assertEquals(listOf(1.0, 2.0, 3.0, 4.0, 5.0), analysis.zoneSeconds)
        assertEquals(600.0, analysis.uphillMeters, 0.0)
        assertEquals(200.0, analysis.downhillMeters, 0.0)
        assertEquals(2.5, analysis.maxSpeed, 0.0)
        assertEquals(1012.0 to 1067.0, analysis.altitudes)
        assertEquals(3, analysis.splits.size)
        assertFalse(analysis.splits[0].isFastest)
        assertTrue(analysis.splits[1].isFastest)
        assertNull(analysis.splits[1].heartRate)
        assertEquals(WorkoutAnalysis.Split(300.0, 220.0, 120.0, isFastest = false), analysis.splits[2])
        // Without heights, none; without splits, none.
        val bare = WorkoutAnalysis.read(
            DoubleArray(11) {
                if (it == 10) {
                    -1.0
                } else if (it in 8..9) {
                    unknown
                } else {
                    0.0
                }
            },
        )
        assertTrue(bare.splits.isEmpty())
        assertNull(bare.altitudes)
    }
}
