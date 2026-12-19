package app.organicmaps.wear.route

import android.content.Context
import androidx.test.core.app.ApplicationProvider
import app.organicmaps.wear.map.MapModel
import app.organicmaps.wear.map.MapRenderer
import app.organicmaps.wear.protocol.WearActivity
import app.organicmaps.wear.protocol.WearWorkout
import org.junit.Assert.assertEquals
import org.junit.Test
import org.junit.runner.RunWith
import org.mockito.Mockito.mock
import org.mockito.Mockito.`when`
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

// F30: a short workout reaches the phone's health data only once the user keeps it, never after Delete.
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class NavigatorHealthTest {
    private val workout = mock(Workout::class.java)
    private val sent = mutableListOf<WearWorkout>()
    private val navigator =
        Navigator(
            ApplicationProvider.getApplicationContext<Context>(),
            mock(MapRenderer::class.java),
            mock(MapModel::class.java),
            mock(TurnTaps::class.java),
            mock(VoiceGuide::class.java),
            workout,
        ).apply { onWorkoutDone = { sent += it } }

    private fun stopAfter(meters: Double): WorkoutSummary {
        val summary =
            WorkoutSummary(
                isReached = false,
                isFree = true,
                name = "",
                type = RouteType.PEDESTRIAN,
                startMillis = 1_000L + meters.toLong(),
                endMillis = 61_000L,
                seconds = 60.0,
                meters = meters,
                ascent = null,
                descent = null,
                readings = WorkoutSensors.Readings(),
                samples = emptyList(),
                track = WorkoutSummary.Track(FloatArray(0)),
                laps = emptyList(),
            )
        `when`(workout.history).thenReturn(mock(WorkoutHistory::class.java))
        `when`(workout.summary(false, "", null, null)).thenReturn(summary)
        `when`(workout.forHealth(summary)).thenReturn(
            WearWorkout(summary.startMillis, summary.endMillis, WearActivity.WALKING, "", meters),
        )
        navigator.stop()
        return summary
    }

    @Test
    fun shortWorkoutWaitsUntilKept() {
        val summary = stopAfter(meters = 120.0)
        assertEquals(0, sent.size)
        navigator.summaryLeft(summary.id, isDeleted = false)
        assertEquals(1, sent.size)
        // Left once more (the screen disposed after the map): not sent twice.
        navigator.summaryLeft(summary.id, isDeleted = false)
        assertEquals(1, sent.size)
    }

    @Test
    fun deletedShortWorkoutIsNeverSent() {
        val summary = stopAfter(meters = 120.0)
        navigator.summaryLeft(summary.id, isDeleted = true)
        navigator.summaryLeft(summary.id, isDeleted = false)
        assertEquals(0, sent.size)
    }

    @Test
    fun longWorkoutIsSentAtOnce() {
        stopAfter(meters = 2_000.0)
        assertEquals(1, sent.size)
    }
}
