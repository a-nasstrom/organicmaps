package app.organicmaps.sdk.wear.gms

import android.health.connect.HealthPermissions
import android.health.connect.datatypes.DistanceRecord
import android.health.connect.datatypes.ExerciseSegmentType
import android.health.connect.datatypes.ExerciseSessionRecord
import android.health.connect.datatypes.ExerciseSessionType
import android.health.connect.datatypes.HeartRateRecord
import android.health.connect.datatypes.StepsRecord
import android.health.connect.datatypes.TotalCaloriesBurnedRecord
import app.organicmaps.wear.protocol.WearActivity
import app.organicmaps.wear.protocol.WearWorkout
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class HealthRecordsTest {
    private val start = 1_700_000_000_000L
    private val workout =
        WearWorkout(
            startMillis = start,
            endMillis = start + 600_000,
            activity = WearActivity.HIKING,
            title = "GR 7",
            meters = 800.0,
            ascent = 25.0,
            kcal = 67.0,
            steps = 1000,
            route = List(3) { position(it * 60_000L) },
            heartRates = listOf(WearWorkout.HeartRate(start + 1000, 101), WearWorkout.HeartRate(start + 2000, 0)),
            pauses = listOf(start + 100_000 to start + 200_000),
        )

    @Test
    fun writesWhatIsAllowed() {
        val all = HealthRecords.of(workout) { true }
        assertEquals(6, all.size)
        val session = all.filterIsInstance<ExerciseSessionRecord>().single()
        assertEquals(ExerciseSessionType.EXERCISE_SESSION_TYPE_HIKING, session.exerciseType)
        assertEquals("GR 7", session.title.toString())
        assertEquals(3, session.route!!.routeLocations.size)
        assertEquals(ExerciseSegmentType.EXERCISE_SEGMENT_TYPE_PAUSE, session.segments.single().segmentType)
        assertEquals(800.0, all.filterIsInstance<DistanceRecord>().single().distance.inMeters, 0.0)
        // Small calories are the platform's unit.
        assertEquals(67_000.0, all.filterIsInstance<TotalCaloriesBurnedRecord>().single().energy.inCalories, 0.0)
        // No beat is not a heart rate.
        assertEquals(listOf(101L), all.filterIsInstance<HeartRateRecord>().single().samples.map { it.beatsPerMinute })

        val onlySession = HealthRecords.of(workout) { it == HealthPermissions.WRITE_EXERCISE }
        assertFalse((onlySession.single() as ExerciseSessionRecord).hasRoute())
    }

    @Test
    fun theSameWorkoutHasTheSameIds() {
        val ids = { HealthRecords.of(workout) { true }.map { it.metadata.clientRecordId } }
        assertEquals(ids(), ids())
        assertEquals(6, ids().toSet().size)
    }

    @Test
    fun whatTheWatchDoesNotKnowIsNotWritten() {
        val bare = WearWorkout(start, start + 60_000, WearActivity.BIKING, "", 0.0, steps = 0)
        val records = HealthRecords.of(bare) { true }
        assertEquals(1, records.size)
        assertTrue(records.none { it is StepsRecord })
    }

    @Test
    fun theWayIsWithinTheSessionAndInOrder() {
        val way =
            workout.copy(
                // The GPS's clock a little off: before the start, twice the same, back, and at the very end.
                route = listOf(-500L, 0L, 1000L, 1000L, 900L, 2000L, 600_000L).map(::position),
            )
        assertEquals(listOf(0L, 1000L, 2000L), HealthRecords.route(way).map { it.millis - start })
        val long = workout.copy(endMillis = start + 40_000_000, route = List(40_000) { position(it * 1000L) })
        val kept = HealthRecords.route(long)
        assertEquals(5000, kept.size)
        assertEquals(long.route.last(), kept.last())
        assertTrue(kept.zipWithNext().all { (a, b) -> a.millis < b.millis })
    }

    @Test
    fun pausesAreWithinTheSessionAndApart() {
        val paused =
            workout.copy(
                pauses =
                    listOf(-5000L to 10_000L, 5_000L to 20_000L, 30_000L to 30_000L, 590_000L to 700_000L)
                        .map { (from, to) -> start + from to start + to },
            )
        assertEquals(
            listOf(0L to 10_000L, 10_000L to 20_000L, 590_000L to 600_000L),
            HealthRecords.pauses(paused).map { (from, to) -> from - start to to - start },
        )
    }

    private fun position(after: Long) = WearWorkout.Position(start + after, 42.5, 1.5, 1000.0)

    /** What a workout wrote is found again by its start, to be deleted when the user deletes it on the watch. */
    @Test
    fun deletesWhatItWrites() {
        val written = HealthRecords.of(workout) { true }.map { it.metadata.clientRecordId }
        val filters = HealthRecords.idFilters(start) { true }.map { it.clientRecordId }
        assertTrue(filters.containsAll(written))
        assertEquals(6, filters.size)
    }

    /**
     * Some kinds allowed only (review 2 R3-4): only those are deleted, as Health Connect refuses the rest, and all
     * that was written with them.
     */
    @Test
    fun deletesOnlyAllowedKinds() {
        val allowed = setOf(HealthPermissions.WRITE_EXERCISE, HealthPermissions.WRITE_DISTANCE)
        val written = HealthRecords.of(workout) { it in allowed }.map { it.metadata.clientRecordId }
        val filters = HealthRecords.idFilters(start) { it in allowed }.map { it.clientRecordId }
        assertEquals(written.toSet(), filters.toSet())
        assertEquals(2, filters.size)
        assertTrue(HealthRecords.idFilters(start) { false }.isEmpty())
    }
}
