package app.organicmaps.wear.route

import androidx.test.core.app.ApplicationProvider
import app.organicmaps.wear.R
import app.organicmaps.wear.ui.coordinatesText
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test
import org.junit.runner.RunWith
import org.mockito.Mockito.mock
import org.mockito.Mockito.`when`
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

/** What is told outside of the app in each state of an outing. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class OutingTest {
    private val workout = mock(Workout::class.java).also {
        `when`(it.type).thenReturn(RouteType.BICYCLE)
        `when`(it.values).thenReturn(Workout.Values(meters = 1200.0))
        `when`(it.seconds).thenReturn(300.0)
    }
    private val guide = mock(Guide::class.java)
    private val recovery = mock(RouteRecovery::class.java)
    private val navigator = mock(Navigator::class.java).also {
        `when`(it.app).thenReturn(ApplicationProvider.getApplicationContext())
        `when`(it.workout).thenReturn(workout)
        `when`(it.guide).thenReturn(guide)
        `when`(it.recovery).thenReturn(recovery)
        `when`(it.type).thenReturn(RouteType.PEDESTRIAN)
        `when`(it.arrivalSeconds).thenReturn(600.0)
        `when`(it.phase).thenReturn(Navigator.Phase.IDLE)
    }

    private fun follow(step: GuidanceStep?, state: NavigationState? = turn()) {
        `when`(navigator.phase).thenReturn(Navigator.Phase.NAVIGATING)
        `when`(workout.isRunning).thenReturn(true)
        `when`(guide.step()).thenReturn(step)
        `when`(guide.state).thenReturn(state)
    }

    private fun pause(by: Workout.WorkoutPause) {
        `when`(workout.isPaused).thenReturn(true)
        `when`(workout.pause).thenReturn(by)
    }

    @Test
    fun nothingWithoutAnOuting() {
        assertEquals(Outing.None, Outing.of(navigator))
        `when`(navigator.phase).thenReturn(Navigator.Phase.PREVIEW)
        assertEquals(Outing.None, Outing.of(navigator))
        // Killed and not continued yet.
        `when`(workout.isRunning).thenReturn(true)
        `when`(recovery.asked)
            .thenReturn(Workout.Recovered(RouteType.PEDESTRIAN, true, "", isEnded = false))
            .thenReturn(null)
        assertEquals(Outing.None, Outing.of(navigator))
        // Over, by the arrival or by the user.
        follow(null)
        `when`(navigator.phase).thenReturn(Navigator.Phase.IDLE)
        `when`(workout.isRunning).thenReturn(false)
        assertEquals(Outing.None, Outing.of(navigator))
    }

    @Test
    fun aRecordingItsWayAndWhyItStands() {
        `when`(workout.isRunning).thenReturn(true)
        assertEquals(Outing.Recording(RouteType.BICYCLE, 1200.0, 300.0, null), Outing.of(navigator))
        fun standing() = (Outing.of(navigator) as Outing.Recording).standing
        pause(Workout.WorkoutPause.BY_ITSELF)
        assertEquals(Standing.AUTO_PAUSED, standing())
        pause(Workout.WorkoutPause.BY_USER)
        assertEquals(Standing.PAUSED, standing())
        `when`(workout.isPauseProvisional).thenReturn(true)
        assertEquals(Standing.NO_POSITION, standing())
        // A route planned meanwhile.
        `when`(navigator.phase).thenReturn(Navigator.Phase.PREVIEW)
        assertEquals(Standing.NO_POSITION, standing())
    }

    @Test
    fun aRouteItsTurnAndWhyItStands() {
        follow(GuidanceStep.NextTurn(turn()))
        fun outing() = Outing.of(navigator) as Outing.Route
        assertEquals(GuidanceStep.NextTurn(turn()), outing().step)
        assertNull(outing().standing)
        pause(Workout.WorkoutPause.BY_ITSELF)
        assertEquals(Standing.AUTO_PAUSED, outing().standing)
        pause(Workout.WorkoutPause.BY_USER)
        assertEquals(Standing.PAUSED, outing().standing)
        // Not settled yet.
        `when`(workout.isPauseProvisional).thenReturn(true)
        assertNull(outing().standing)
        `when`(workout.isPositionLost).thenReturn(true)
        assertEquals(Standing.NO_POSITION, outing().standing)
    }

    @Test
    fun theFinishByItsOwnNameOnly() {
        follow(null)
        fun name(point: Navigator.Point?): String {
            `when`(navigator.destination).thenReturn(point)
            return (Outing.of(navigator) as Outing.Route).name
        }
        assertEquals("", name(null))
        assertEquals("Kreuzbergl", name(Navigator.Point("Kreuzbergl", 46.63, 14.29)))
        val bare = Navigator.Point(coordinatesText(46.63, -14.29), 46.63, -14.29)
        assertEquals("", name(bare))
        // Built, it ends on the road; after a kill the place asked for is not known.
        assertEquals("", name(bare.endingOn(floatArrayOf(46.62f, -14.30f, 46.6302f, -14.2903f))))
        assertEquals("", name(bare.copy(lat = 46.6302, lon = -14.2903)))
        assertEquals("", name(Navigator.Point(navigator.app.getString(R.string.p2p_your_location), 46.63, 14.29)))
        assertEquals("46.63", name(Navigator.Point("46.63", 46.63, 14.29)))
    }

    private fun turn(street: String = "Camí Vell") = NavigationState(
        onRoute = true,
        isFinished = false,
        isStopReached = false,
        isWrongWay = false,
        isOffRoute = false,
        isOnApproach = false,
        notice = Notice.NONE,
        turn = Turn.RIGHT,
        thenTurn = Turn.NONE,
        roundaboutExit = 0,
        metersToTurn = 300.0,
        metersLeft = 2000.0,
        secondsLeft = 1500.0,
        routeMetersLeft = 2000.0,
        completion = 0.1,
        snap = null,
        rejoinMeters = 0.0,
        rejoinCourse = -1.0,
        metersToRoute = null,
        nextStreet = street,
        voiceText = "",
    )
}
