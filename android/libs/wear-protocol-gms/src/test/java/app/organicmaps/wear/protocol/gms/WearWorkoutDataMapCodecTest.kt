package app.organicmaps.wear.protocol.gms

import app.organicmaps.wear.protocol.WearActivity
import app.organicmaps.wear.protocol.WearHealthData
import app.organicmaps.wear.protocol.WearWorkout
import com.google.android.gms.wearable.DataMap
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class WearWorkoutDataMapCodecTest {
    private val workout =
        WearWorkout(
            startMillis = 1_000_000,
            endMillis = 1_600_000,
            activity = WearActivity.HIKING,
            title = "GR 7",
            meters = 1234.5,
            ascent = 87.0,
            kcal = 120.5,
            steps = 1500,
            // Halves and quarters are the same in a float.
            route =
                listOf(
                    WearWorkout.Position(1_000_000, 42.5, 1.5, 1012.5),
                    WearWorkout.Position(1_010_000, 42.75, 1.25, null),
                ),
            heartRates = listOf(WearWorkout.HeartRate(1_005_000, 101)),
            pauses = listOf(1_100_000L to 1_200_000L, 1_300_000L to 1_310_000L),
        )

    @Test
    fun roundTrip() {
        assertEquals(workout, WearWorkoutDataMapCodec.decode(encoded(workout)))
        val bare = WearWorkout(1_000_000, 1_600_000, WearActivity.BIKING, "", 10.0)
        assertEquals(bare, WearWorkoutDataMapCodec.decode(encoded(bare)))
    }

    @Test
    fun whatIsNotUnderstoodIsNotDecoded() {
        assertNull(WearWorkoutDataMapCodec.decode(DataMap()))
        val newer = encoded(workout).apply { putInt(WearHealthData.KEY_VERSION, WearHealthData.VERSION + 1) }
        assertNull(WearWorkoutDataMapCodec.decode(newer))
        assertNull(WearWorkoutDataMapCodec.decode(encoded(workout).apply { putString("activity", "FLYING") }))
        assertNull(WearWorkoutDataMapCodec.decode(encoded(workout).apply { putLongArray("route_times", LongArray(1)) }))
        assertNull(WearWorkoutDataMapCodec.decode(encoded(workout.copy(endMillis = workout.startMillis))))
    }

    private fun encoded(workout: WearWorkout) = DataMap().also { WearWorkoutDataMapCodec.encode(it, workout) }
}
