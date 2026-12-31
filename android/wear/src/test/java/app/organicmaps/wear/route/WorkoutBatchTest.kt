package app.organicmaps.wear.route

import android.location.Location
import app.organicmaps.wear.core.SessionNative
import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import org.junit.runner.RunWith
import org.mockito.Mockito.RETURNS_DEFAULTS
import org.mockito.Mockito.mock
import org.mockito.Mockito.mockStatic
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

/** All positions of a batch reach the core in their order, the screen is updated once (PWR-19). */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35], instrumentedPackages = ["app.organicmaps.wear.core"])
class WorkoutBatchTest {
    @get:Rule
    val folder = TemporaryFolder()

    private fun at(seconds: Long) = Location("gps").apply { elapsedRealtimeNanos = seconds * 1_000_000_000 }

    @Test
    fun theEarlierOnesAreForTheWayOnly() {
        val calls = mutableListOf<String>()
        val native =
            mockStatic(SessionNative::class.java) { call ->
                calls += call.method.name
                when {
                    call.method.name == "nativeFix" -> {
                        // The time, the route's height and whether an earlier one of a batch.
                        calls[calls.lastIndex] = "fix ${call.arguments[1]} ${call.arguments[10]} ${call.arguments[11]}"
                        null
                    }

                    call.method.returnType == Long::class.java -> 7L

                    // Nothing happened, nothing is marked.
                    call.method.name in listOf("nativeTakeEvents", "nativeMarks") -> DoubleArray(0)

                    call.method.returnType == DoubleArray::class.java -> DoubleArray(ENOUGH)

                    else -> RETURNS_DEFAULTS.answer(call)
                }
            }
        native.use {
            val workout =
                Workout(
                    sensors = mock(WorkoutSensors::class.java),
                    taps = mock(TurnTaps::class.java),
                    history = mock(WorkoutHistory::class.java),
                    journal = File(folder.root, "workout.journal"),
                    inputs = Workout.Inputs({ true }, { null }, { 5.0 }, { false }),
                )
            // Without a workout nothing is kept.
            workout.addEarlier(listOf(at(1)))
            assertEquals(emptyList<String>(), calls)

            workout.begin(RouteType.PEDESTRIAN, isFree = true, waitsForRoute = false, at = null, name = "")
            calls.clear()
            workout.addEarlier(listOf(at(2), at(3)))
            workout.add(at(4), isGuided = false) { 500.0 }
            assertEquals(
                listOf("fix 2.0 NaN true", "fix 3.0 NaN true", "fix 4.0 500.0 false"),
                calls.filter { it.startsWith("fix") },
            )
            assertEquals(1, calls.count { it == "nativeSnapshot" })
        }
    }

    private companion object {
        const val ENOUGH = 32
    }
}
