package app.organicmaps.wear.route

import android.content.Context
import androidx.test.core.app.ApplicationProvider
import app.organicmaps.wear.HealthHold
import app.organicmaps.wear.map.MapModel
import app.organicmaps.wear.map.MapRenderer
import app.organicmaps.wear.protocol.WearActivity
import app.organicmaps.wear.protocol.WearWorkout
import org.junit.Assert.assertEquals
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import org.junit.runner.RunWith
import org.mockito.Mockito.mock
import org.mockito.Mockito.`when`
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

// F30, review 2 P1-9: a workout reaches the phone's health data only once the user keeps it, never after Delete,
// whose record is then deleted on the phone; a kill with the summary open loses nothing.
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class NavigatorHealthTest {
    private val workout = mock(Workout::class.java)

    @get:Rule
    val folder = TemporaryFolder()

    private val sent = mutableListOf<WearWorkout>()
    private val deleted = mutableListOf<Long>()
    private val hold by lazy { HealthHold(folder.newFolder("hold")) }
    private val navigator =
        Navigator(
            ApplicationProvider.getApplicationContext<Context>(),
            mock(MapRenderer::class.java),
            mock(MapModel::class.java),
            mock(TurnTaps::class.java),
            mock(VoiceGuide::class.java),
            workout,
        ).apply {
            onWorkoutDone = { hold.hold(it) }
            // As AppSession.
            onSummaryLeft = { id, isDeleted -> hold.left(id, isDeleted, sent::add, deleted::add) }
        }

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
    fun workoutWaitsUntilKept() {
        for (meters in listOf(120.0, 2_000.0)) {
            val summary = stopAfter(meters)
            assertEquals(0, sent.size)
            navigator.summaryLeft(summary.id, isDeleted = false)
            assertEquals(1, sent.size)
            assertEquals(summary.startMillis, sent.single().startMillis)
            // Left once more (the screen disposed after the map): not sent twice.
            navigator.summaryLeft(summary.id, isDeleted = false)
            assertEquals(1, sent.size)
            sent.clear()
        }
    }

    @Test
    fun deletedWorkoutIsNeverSent() {
        val summary = stopAfter(meters = 2_000.0)
        navigator.summaryLeft(summary.id, isDeleted = true)
        navigator.summaryLeft(summary.id, isDeleted = false)
        assertEquals(0, sent.size)
        assertEquals(emptyList<Long>(), deleted)
        // Deleted later from the list, already sent: deleted on the phone.
        navigator.summaryLeft(summary.id, isDeleted = true)
        assertEquals(listOf(summary.id), deleted)
    }

    @Test
    fun workoutKeptAndSentIsDeletedFromTheHistoryByItsId() {
        val summary = stopAfter(meters = 2_000.0)
        navigator.summaryLeft(summary.id, isDeleted = false)
        assertEquals(1, sent.size)
        // Opened again from the history, left, opened and deleted: once, though the screen is disposed after.
        navigator.summaryLeft(summary.id, isDeleted = false)
        assertEquals(emptyList<Long>(), deleted)
        navigator.summaryLeft(summary.id, isDeleted = true)
        navigator.summaryLeft(summary.id, isDeleted = false)
        assertEquals(listOf(sent.single().startMillis), deleted)
        assertEquals(1, sent.size)
    }

    @Test
    fun heldWorkoutSurvivesAKill() {
        val summary = stopAfter(meters = 2_000.0)
        val relaunched = HealthHold(folder.root.resolve("hold"))
        assertEquals(listOf(summary.startMillis), relaunched.takeAll().map { it.startMillis })
        assertEquals(emptyList<WearWorkout>(), relaunched.takeAll())
    }
}
