package app.organicmaps.wear.route

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class WorkoutHistoryTest {
    @get:Rule
    val folder = TemporaryFolder()

    @Test
    fun aWorkoutIsReadAsItWasWritten() {
        val workout = workout(start = 1_000, samples = 3)
        assertEquals(workout, WorkoutHistory.read(WorkoutHistory.write(workout)))
        // Without the sensors, the heights and a way.
        val bare =
            workout.copy(
                ascent = null,
                descent = null,
                readings = WorkoutSensors.Readings(),
                samples = listOf(Sample(1.0, 2.0, null, null)),
                track = WorkoutSummary.Track(FloatArray(0)),
                laps = emptyList(),
            )
        assertEquals(bare, WorkoutHistory.read(WorkoutHistory.write(bare)))
        assertFalse(bare.track.isShown)
        // Of no kind: written without a crash on the history's thread, read back neutral.
        val neutral = workout.copy(type = null)
        assertEquals(neutral, WorkoutHistory.read(WorkoutHistory.write(neutral)))
    }

    /**
     * A drive or a ride on public transport saved by an older version still opens, of no kind the watches have: shown
     * neutral, not as a walk.
     */
    @Test
    fun anOldDriveOrTransitOpensOfNoKind() {
        for (gone in listOf("CAR", "TRANSIT")) {
            val old = WorkoutHistory.write(workout(start = 1_000)).replace("\"BICYCLE\"", "\"$gone\"")
            val read = WorkoutHistory.read(old)
            assertNull(read.type)
            assertEquals(1_234.5, read.meters, 0.0)
        }
    }

    /** The list opened after a workout ended has the earlier ones too. */
    @Test
    fun theEarlierOnesAreReadAfterOneIsSaved() {
        WorkoutHistory(folder.root).save(workout(start = 1_000))
        waitForFiles(1)
        val history = WorkoutHistory(folder.root)
        history.save(workout(start = 2_000))
        assertEquals(2_000L, history.find(2_000)?.id)
        history.load()
        waitFor { history.items?.size == 2 }
        assertEquals(listOf(2_000L, 1_000L), history.items?.map { it.id })
        history.delete(history.items!!.first())
        waitForFiles(1)
        assertNull(history.find(2_000))
    }

    @Test
    fun theOldestGo() {
        val history = WorkoutHistory(folder.root)
        for (i in 1..WorkoutHistory.MAX_COUNT + 2) history.save(workout(start = i * 1_000L))
        assertEquals(WorkoutHistory.MAX_COUNT, history.items?.size)
        waitFor { folder.root.list()?.sorted()?.contains("${(WorkoutHistory.MAX_COUNT + 2) * 1_000}.json") == true }
        waitForFiles(WorkoutHistory.MAX_COUNT)
        assertFalse(folder.root.list()!!.contains("1000.json"))
    }

    @Test
    fun aLongWorkoutIsKeptThinnedWithItsEnds() {
        val long = workout(start = 1_000, samples = 1_500)
        val kept = WorkoutHistory.thinned(long)
        assertEquals(600, kept.samples.size)
        assertEquals(long.samples.first(), kept.samples.first())
        assertEquals(long.samples.last(), kept.samples.last())
        assertEquals(1_200, kept.track.latLons.size)
        assertEquals(long.track.latLons.last(), kept.track.latLons.last(), 0f)
    }

    @Test
    fun shortWorkoutsAndTheCadence() {
        assertTrue(workout(start = 1).copy(meters = 399.0).isShort)
        assertFalse(workout(start = 1).copy(meters = 400.0).isShort)
        assertEquals(100.0, workout(start = 1).cadence!!, 0.001)
        assertNull(workout(start = 1).copy(seconds = 30.0).cadence)
    }

    /** Run report W3: the track's stretches (the way not counted between them) survive the file and the thinning. */
    @Test
    fun stretchesAreKept() {
        val points = 1_500
        val summary =
            workout(start = 1).copy(
                track =
                    WorkoutSummary.Track(FloatArray(points * 2) { 42.5f + it / 100_000f }, intArrayOf(0, 400, 1_001)),
            )
        assertEquals(listOf(400, 601, 499), summary.track.parts.map { it.size / 2 })
        val read = WorkoutHistory.read(WorkoutHistory.write(summary))
        assertEquals(summary.track, read.track)
        val thinned = WorkoutHistory.thinned(summary).track
        assertEquals(3, thinned.parts.size)
        // The ends of each stretch kept.
        val ends = thinned.parts.map { it[0] to it[it.size - 2] }
        val wanted = summary.track.parts.map { it[0] to it[it.size - 2] }
        assertEquals(wanted, ends)
        // An older file without the stretches: one.
        val old = WorkoutHistory.read(WorkoutHistory.write(summary).replace("\"trackStarts\":[0,400,1001],", ""))
        assertEquals(1, old.track.parts.size)
    }

    private fun waitForFiles(count: Int) = waitFor { folder.root.list()?.size == count }

    private fun waitFor(condition: () -> Boolean) {
        repeat(200) {
            shadowOf(android.os.Looper.getMainLooper()).idle()
            if (condition()) return
            Thread.sleep(10)
        }
        throw AssertionError("Not done in time")
    }

    private fun workout(start: Long, samples: Int = 2) = WorkoutSummary(
        isReached = true,
        isFree = false,
        name = "Dos Caçadors",
        type = RouteType.BICYCLE,
        startMillis = start,
        endMillis = start + 700_000,
        seconds = 600.0,
        meters = 1_234.5,
        ascent = 25.0,
        descent = 3.5,
        readings = WorkoutSensors.Readings(null, 104.5, 150.0, 1_000, 67.25),
        samples = List(samples) { Sample(it * 5.0, it * 7.0, 1_000.0 + it, if (it == 1) null else 100.0 + it) },
        track = WorkoutSummary.Track(FloatArray(samples * 2) { 42.5f + it / 1_000f }),
        laps = listOf(Lap(500.0, 301.5)),
    )
}
