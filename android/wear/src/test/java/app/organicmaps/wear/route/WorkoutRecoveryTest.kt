package app.organicmaps.wear.route

import app.organicmaps.wear.core.SessionNative
import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import org.junit.runner.RunWith
import org.mockito.ArgumentMatchers.anyDouble
import org.mockito.ArgumentMatchers.anyLong
import org.mockito.ArgumentMatchers.anyString
import org.mockito.Mockito.mock
import org.mockito.Mockito.mockStatic
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

// Instrumented, the core's bridge loads no library here.
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35], instrumentedPackages = ["app.organicmaps.wear.core"])
class WorkoutRecoveryTest {
    @get:Rule
    val folder = TemporaryFolder()

    // Killed on the approach and gone on: Lap is among the cards already, as before the kill.
    @Test
    fun onTheApproachLapsAreAsSet() {
        assertEquals(true, countsLaps(lapMeters = 1000.0))
        assertEquals(false, countsLaps(lapMeters = null))
    }

    private fun countsLaps(lapMeters: Double?): Boolean = mockStatic(SessionNative::class.java).use { native ->
        native.`when`<Long> { SessionNative.nativeRecover(anyString(), anyDouble(), anyLong()) }.thenReturn(HANDLE)
        native.`when`<Boolean> { SessionNative.nativeWaitsForRoute(HANDLE) }.thenReturn(true)
        native.`when`<String> { SessionNative.nativeRouteId(HANDLE) }
            .thenReturn(Workout.RouteId(RouteType.PEDESTRIAN, false, "Hut").write())
        val journal = File(folder.root, "workout.journal").apply { writeText("") }
        val workout =
            Workout(
                sensors = mock(WorkoutSensors::class.java),
                taps = mock(TurnTaps::class.java),
                history = mock(WorkoutHistory::class.java),
                journal = journal,
                inputs =
                    Workout.Inputs(
                        autoPauses = { true },
                        lapMeters = { lapMeters },
                        distanceFilter = { 0.0 },
                        isGpsResting = { false },
                    ),
            )
        assertEquals(true, workout.recover()?.waitsForRoute)
        workout.events.countsLaps
    }

    private companion object {
        const val HANDLE = 7L
    }
}
