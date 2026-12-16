package app.organicmaps.wear.route

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class WorkoutTest {
    @Test
    fun samplesComeEachFewSecondsOrMeters() {
        val recorder = Recorder()
        assertTrue(recorder.add(sample(0.0, 0.0)))
        assertFalse(recorder.add(sample(2.0, 3.0)))
        assertTrue(recorder.add(sample(5.0, 7.0)))
        // By car farther in less time.
        assertTrue(recorder.add(sample(6.0, 40.0)))
        assertEquals(listOf(0.0, 5.0, 6.0), recorder.samples.map { it.seconds })
    }

    @Test
    fun ofALongWorkoutEveryOtherSampleIsKeptWithTheLast() {
        val recorder = Recorder()
        for (i in 0..Recorder.MAX_COUNT) recorder.add(sample(i * 5.0, i * 7.0))
        assertEquals(Recorder.MAX_COUNT / 2 + 1, recorder.samples.size)
        assertEquals(0.0, recorder.samples.first().seconds, 0.0)
        assertEquals(Recorder.MAX_COUNT * 5.0, recorder.samples.last().seconds, 0.0)
        assertEquals(20, recorder.recent().size)
    }

    /** The numbers are wearable::Metric's: a field moved in one of the enums would show another's value. */
    @Test
    fun fieldsAreReadAndWrittenByTheCoresNumbers() {
        val pages = MetricPages.read("0,1,2,6;7,3,11,10")
        assertEquals(
            listOf(
                listOf(Metric.ELAPSED_TIME, Metric.DISTANCE, Metric.CURRENT_PACE, Metric.HEART_RATE),
                listOf(Metric.HEART_RATE_ZONE, Metric.AVERAGE_PACE, Metric.STEPS, Metric.ENERGY),
            ),
            pages,
        )
        assertEquals("0,1,2,6;7,3,11,10", MetricPages.write(pages))
        assertEquals(16, Metric.TIME_TO_SUNSET.ordinal)
    }

    @Test
    fun heightsBetweenThePointsOfTheRoute() {
        val elevation = Elevation(floatArrayOf(0f, 100f, 300f), floatArrayOf(10f, 30f, 20f), 20.0, 10.0, 10, 30, 1, 1)
        assertEquals(10f, elevation.altitudeAt(0f), 0f)
        assertEquals(20f, elevation.altitudeAt(50f), 0.001f)
        assertEquals(25f, elevation.altitudeAt(200f), 0.001f)
        // Past the end, by a position a little beyond the finish.
        assertEquals(20f, elevation.altitudeAt(310f), 0f)
    }

    private fun sample(seconds: Double, meters: Double) = Sample(seconds, meters, null, null)
}
