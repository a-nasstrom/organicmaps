package app.organicmaps.wear.route

import android.Manifest
import android.app.Application
import android.content.Context
import androidx.test.core.app.ApplicationProvider
import app.organicmaps.wear.map.MapModel
import app.organicmaps.wear.map.MapRenderer
import java.io.File
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.mockito.Mockito.mock
import org.mockito.Mockito.mockingDetails
import org.mockito.Mockito.verify
import org.mockito.Mockito.`when`
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class NavigatorLocationTest {
    private val workout = mock(Workout::class.java).also { `when`(it.way).thenReturn(WayDone()) }
    private val renderer = mock(MapRenderer::class.java)
    private var asked = 0
    private var retry: (() -> Unit)? = null
    private val navigator =
        Navigator(
            ApplicationProvider.getApplicationContext<Context>(),
            renderer,
            mock(MapModel::class.java),
            mock(TurnTaps::class.java),
            mock(VoiceGuide::class.java),
            workout,
        ).apply {
            onLocationNeeded = {
                ++asked
                retry = it
            }
        }

    private fun begun() = mockingDetails(workout).invocations.count { it.method.name == "begin" }

    @Test
    fun workoutWaitsForTheLocationAccess() {
        navigator.startWorkout(WorkoutKind.WALK)
        assertEquals(1, asked)
        assertEquals(0, begun())

        shadowOf(ApplicationProvider.getApplicationContext<Application>())
            .grantPermissions(Manifest.permission.ACCESS_COARSE_LOCATION)
        navigator.startWorkout(WorkoutKind.WALK)
        assertEquals(1, asked)
        assertEquals(1, begun())
    }

    // F12: given the access, what asked for it goes on without a second press.
    @Test
    fun workoutStartsOnceTheAccessIsGiven() {
        navigator.startWorkout(WorkoutKind.RIDE)
        assertEquals(0, begun())
        shadowOf(ApplicationProvider.getApplicationContext<Application>())
            .grantPermissions(Manifest.permission.ACCESS_FINE_LOCATION)
        checkNotNull(retry).invoke()
        assertEquals(1, asked)
        assertEquals(1, begun())
    }

    // Review 2: Continue of a recovered workout without the location access asks for it, and goes on once given.
    @Test
    fun recoveredWorkoutWaitsForTheLocationAccess() {
        fun resumed() = mockingDetails(workout).invocations.count { it.method.name == "resume" }
        navigator.resumeRecovered()
        assertEquals(1, asked)
        assertEquals(0, resumed())
        shadowOf(ApplicationProvider.getApplicationContext<Application>())
            .grantPermissions(Manifest.permission.ACCESS_FINE_LOCATION)
        checkNotNull(retry).invoke()
        assertEquals(1, resumed())
    }

    // S11: after Continue the recovered route's line is shown before the first position, as watchOS shows it.
    @Test
    fun recoveredLineIsShownBeforeTheFirstPosition() {
        val context = ApplicationProvider.getApplicationContext<Application>()
        shadowOf(context).grantPermissions(Manifest.permission.ACCESS_FINE_LOCATION)
        val line = floatArrayOf(46.62f, 14.30f, 46.63f, 14.31f)
        FollowedRoute(RouteType.PEDESTRIAN, "Lendweg", line).write(File(context.filesDir, "workout.route"))
        navigator.resumeRecovered()
        assertArrayEquals(line, navigator.recoveredLine, 0f)
        assertTrue(navigator.isWaitingToResume)
        verify(renderer).setRoute(line, FloatArray(0))

        navigator.deleteRecovered()
        assertNull(navigator.recoveredLine)
        // Nor does the first position, come after it, start its navigation.
        assertFalse(navigator.isWaitingToResume)
        verify(renderer).setRoute(FloatArray(0), FloatArray(0))
    }
}
