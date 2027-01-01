package app.organicmaps.wear.route

import android.Manifest
import android.app.Application
import android.content.Context
import android.location.LocationManager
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
    private val model = mock(MapModel::class.java)
    private val trail = Trail("Andorra", 42, "GR 7", TrailKind.BICYCLE, 0, 320.0)
    private var asked = 0
    private var retry: (() -> Unit)? = null
    private val navigator =
        Navigator(
            ApplicationProvider.getApplicationContext<Context>(),
            renderer,
            model,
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

    // Switched off for the whole watch, no position comes with the access either.
    @Test
    fun workoutWaitsForTheLocationSwitchedOn() {
        val context = ApplicationProvider.getApplicationContext<Application>()
        shadowOf(context).grantPermissions(Manifest.permission.ACCESS_FINE_LOCATION)
        val location = shadowOf(context.getSystemService(LocationManager::class.java))
        location.setLocationEnabled(false)
        navigator.startWorkout(WorkoutKind.WALK)
        assertEquals(1, asked)
        assertEquals(0, begun())
        location.setLocationEnabled(true)
        checkNotNull(retry).invoke()
        assertEquals(1, begun())
    }

    // Review 2: Continue of a recovered workout without the location access asks for it, and goes on once given.
    @Test
    fun recoveredWorkoutWaitsForTheLocationAccess() {
        fun resumed() = mockingDetails(workout).invocations.count { it.method.name == "resume" }
        navigator.recovery.resume()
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
        navigator.recovery.resume()
        assertArrayEquals(line, navigator.recovery.line, 0f)
        assertTrue(navigator.recovery.isWaiting)
        verify(renderer).setRoute(line, FloatArray(0))

        navigator.recovery.delete()
        assertNull(navigator.recovery.line)
        // Nor does the first position, come after it, start its navigation.
        assertFalse(navigator.recovery.isWaiting)
        verify(renderer).setRoute(FloatArray(0), FloatArray(0))
    }

    // Wear OS run 2, P2-1: killed on the approach, the way to the route's start, the route and the last position are
    // shown before the first fix; ended there, all of it goes.
    @Test
    fun killedOnTheApproachItsWayIsShown() {
        val context = ApplicationProvider.getApplicationContext<Application>()
        val prefs = context.getSharedPreferences("route", Context.MODE_PRIVATE)
        ApproachPosition(prefs).keep(46.61, 14.30)
        `when`(workout.waitsForRoute).thenReturn(true)
        val (line, approach) = recoverWithAnApproach(context)
        verify(renderer).setRoute(line, approach)
        verify(model).followFrom(46.61, 14.30)

        navigator.recovery.delete()
        verify(renderer).setRoute(FloatArray(0), FloatArray(0))
        verify(model).setWorkoutMark(null)
        assertNull(ApproachPosition(prefs).last)
    }

    // The same with a workout that counts the approach: its journal has the position.
    @Test
    fun killedOnACountedApproachItsWayIsShown() {
        val (line, approach) = recoverWithAnApproach(ApplicationProvider.getApplicationContext(), isOnApproach = true)
        verify(renderer).setRoute(line, approach)
    }

    // On the route the approach is behind: only the route's line.
    @Test
    fun killedOnTheRouteItsApproachIsNotShown() {
        val (line, _) = recoverWithAnApproach(ApplicationProvider.getApplicationContext())
        verify(renderer).setRoute(line, FloatArray(0))
    }

    private fun recoverWithAnApproach(
        context: Application,
        isOnApproach: Boolean = false,
    ): Pair<FloatArray, FloatArray> {
        shadowOf(context).grantPermissions(Manifest.permission.ACCESS_FINE_LOCATION)
        val line = floatArrayOf(46.62f, 14.30f, 46.63f, 14.31f)
        val approach = floatArrayOf(46.60f, 14.30f, 46.62f, 14.30f)
        val entry = FollowedRoute.Entry(approach = approach, isOnApproach = isOnApproach)
        FollowedRoute(RouteType.PEDESTRIAN, "Trail", line, entry = entry)
            .write(File(context.filesDir, "workout.route"))
        navigator.recovery.resume()
        return line to approach
    }

    // "To here" of a trail waits as a place's, knowing the trail: its nearest point is of the start to come.
    @Test
    fun aTrailWaitsForTheStart() {
        val far = TrailGoal.Found(46.63, 14.28, isOnTrail = false)
        assertTrue(navigator.routeTo(trail, far))
        val waiting = checkNotNull(navigator.waitingDestination)
        assertEquals("GR 7", waiting.name)
        assertEquals(trail, waiting.trail)
        assertEquals(RouteType.BICYCLE, navigator.type)
        // Near the map's middle, not the user.
        assertTrue(navigator.routeTo(trail, far.copy(isOnTrail = true)))
        assertFalse(navigator.trailGoal.isToldOnTrail)
    }

    @Test
    fun onTheTrailNoRouteIsBuilt() {
        `when`(model.myPosition()).thenReturn(46.63 to 14.28)
        assertFalse(navigator.routeTo(trail, TrailGoal.Found(46.63, 14.28, isOnTrail = true)))
        assertTrue(navigator.trailGoal.isToldOnTrail)
        assertEquals(Navigator.Phase.IDLE, navigator.phase)
        assertNull(navigator.waitingDestination)
        assertTrue(navigator.routeTo(trail, TrailGoal.Found(46.63, 14.29, isOnTrail = false)))
        assertEquals(Navigator.Phase.BUILDING, navigator.phase)
        assertEquals("GR 7", navigator.destination?.name)
        assertNull(navigator.destination?.trail)
    }

    // A changed route leaves the map where the user looks; a new one is shown whole, also changed before it is built.
    @Test
    fun aNewRouteAndOneChangedInAListAreShownWhole() {
        fun shown(phase: Navigator.Phase, wasToBe: Boolean = true, isNewWay: Boolean = false, isSeen: Boolean = true) =
            showsWhole(isNewWay, isSeen, phase, wasToBe)
        assertTrue(shown(Navigator.Phase.IDLE, wasToBe = false))
        assertFalse(shown(Navigator.Phase.PREVIEW))
        assertFalse(shown(Navigator.Phase.NAVIGATING))
        assertTrue(shown(Navigator.Phase.BUILDING))
        assertFalse(shown(Navigator.Phase.BUILDING, wasToBe = false))
        // A trail, a track or a round trip in place of the route planned.
        assertTrue(shown(Navigator.Phase.PREVIEW, isNewWay = true))
        assertTrue(shown(Navigator.Phase.BUILDING, wasToBe = false, isNewWay = true))
        // A bookmark for its finish; a stop taken out of the route followed.
        assertTrue(shown(Navigator.Phase.PREVIEW, isSeen = false))
        assertTrue(shown(Navigator.Phase.BUILDING, wasToBe = false, isSeen = false))
        assertFalse(shown(Navigator.Phase.NAVIGATING, isSeen = false))
    }
}
