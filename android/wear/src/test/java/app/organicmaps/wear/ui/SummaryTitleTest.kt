package app.organicmaps.wear.ui

import app.organicmaps.wear.R
import app.organicmaps.wear.route.RouteType
import app.organicmaps.wear.route.WorkoutSensors
import app.organicmaps.wear.route.WorkoutSummary
import org.junit.Assert.assertEquals
import org.junit.Test

class SummaryTitleTest {
    @Test
    fun recordingIsOneInTheHistoryToo() {
        assertEquals(R.string.track_recording_title, summaryTitle(workout(isFree = true)))
    }

    @Test
    fun navigationByItsEnd() {
        assertEquals(R.string.trip_finished, summaryTitle(workout(isReached = true)))
        assertEquals(R.string.watch_navigation_stopped, summaryTitle(workout()))
    }

    @Test
    fun kindGoneFromTheWatchesIsAWorkout() {
        assertEquals(R.string.watch_workout, summaryTitle(workout(type = null)))
    }

    private fun workout(isReached: Boolean = false, isFree: Boolean = false, type: RouteType? = RouteType.PEDESTRIAN) =
        WorkoutSummary(
            isReached = isReached,
            isFree = isFree,
            name = "",
            type = type,
            startMillis = 1_000,
            endMillis = 61_000,
            seconds = 60.0,
            meters = 100.0,
            ascent = null,
            descent = null,
            readings = WorkoutSensors.Readings(),
            samples = emptyList(),
            track = WorkoutSummary.Track(FloatArray(0)),
            laps = emptyList(),
        )
}
