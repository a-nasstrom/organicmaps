package app.organicmaps.wear.route

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class WorkoutTest {
    /** The journal's header keeps what the workout was: a recovery takes it again, a name with ';' too. */
    @Test
    fun routeIdIsReadBack() {
        val id = Workout.RouteId(RouteType.PEDESTRIAN, isFree = true, isHike = true, name = "Ridge; north")
        assertEquals(id, Workout.RouteId.read(id.write()))
        assertEquals(Workout.RouteId(RouteType.PEDESTRIAN, false, false, ""), Workout.RouteId.read(""))
        assertTrue(Workout.RouteId.read("1;1;0;").isFree)
        // Along a track before the hike could be chosen: a hike.
        assertTrue(Workout.RouteId.read("0;0;1;Ridge").isHike)
        // A drive or a ride on public transport of an older version, recovered: a walk.
        assertEquals(RouteType.PEDESTRIAN, Workout.RouteId.read("2;1;0;").type)
        assertEquals(RouteType.PEDESTRIAN, Workout.RouteId.read("3;0;0;").type)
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
}
