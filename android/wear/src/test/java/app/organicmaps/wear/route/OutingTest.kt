package app.organicmaps.wear.route

import android.content.Context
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
    private val context = ApplicationProvider.getApplicationContext<Context>()
    private val workout = mock(Workout::class.java).also {
        `when`(it.type).thenReturn(RouteType.BICYCLE)
        `when`(it.values).thenReturn(Workout.Values(meters = 1200.0))
        `when`(it.seconds).thenReturn(300.0)
    }
    private val guide = mock(Guide::class.java)
    private val navigator = mock(Navigator::class.java).also {
        `when`(it.workout).thenReturn(workout)
        `when`(it.guide).thenReturn(guide)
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

    private fun sign() = (Outing.of(navigator) as Outing.Route).sign(context) { "Turn right." }

    private fun sign(step: GuidanceStep?, state: NavigationState? = turn()): OutingSign? {
        follow(step, state)
        return sign()
    }

    private fun words(text: Int, vararg args: Any) = context.getString(text, *args)

    @Test
    fun nothingWithoutAnOuting() {
        assertEquals(Outing.None, Outing.of(navigator))
        `when`(navigator.phase).thenReturn(Navigator.Phase.PREVIEW)
        assertEquals(Outing.None, Outing.of(navigator))
        // Killed and not continued yet.
        `when`(workout.isRunning).thenReturn(true)
        `when`(navigator.recovered)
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
    fun theNextTurnWithItsStreetOrInWords() {
        assertEquals(OutingSign(R.drawable.ic_turn_right, "Camí Vell"), sign(GuidanceStep.NextTurn(turn())))
        val nameless = turn(street = "")
        assertEquals(OutingSign(R.drawable.ic_turn_right, "Turn right."), sign(GuidanceStep.NextTurn(nameless)))
        assertNull(sign(null, null))
    }

    /** They would be late. */
    @Test
    fun noMetersInTheWords() {
        val missed = GuidanceStep.StopMissed("B", 120.0)
        assertEquals(OutingSign(R.drawable.ic_skip_stop, words(R.string.watch_skip_stop, "B")), sign(missed))
        val off = GuidanceStep.OffRoute(60.0, -1.0)
        assertEquals(OutingSign(R.drawable.ic_error, words(R.string.watch_off_route)), sign(off))
    }

    @Test
    fun theStatesOfTheGuidance() {
        val steps =
            mapOf(
                GuidanceStep.WrongWay to R.string.watch_turn_around,
                GuidanceStep.Rerouting to R.string.watch_rerouting,
                GuidanceStep.RouteStart to R.string.watch_route_start,
                GuidanceStep.StopReached to R.string.watch_stop_reached,
            )
        for ((step, text) in steps) assertEquals(OutingSign(step.icon, words(text)), sign(step))
    }

    @Test
    fun aPlaceAheadLeavesTheTurn() {
        val near = GuidanceStep.Near(AheadPoint(AheadKind.WATER, "Font", 42.5, 1.5, 100.0))
        assertEquals("Camí Vell", sign(near)?.words)
    }

    @Test
    fun theUsersPauseAndALostPositionInPlaceOfTheTurn() {
        follow(GuidanceStep.NextTurn(turn()))
        // At a traffic light.
        pause(Workout.WorkoutPause.BY_ITSELF)
        assertEquals("Camí Vell", sign()?.words)
        pause(Workout.WorkoutPause.BY_USER)
        assertEquals(OutingSign(R.drawable.ic_pause, words(R.string.watch_paused)), sign())
        // Not settled yet.
        `when`(workout.isPauseProvisional).thenReturn(true)
        assertEquals("Camí Vell", sign()?.words)
        `when`(workout.isPositionLost).thenReturn(true)
        assertEquals(OutingSign(R.drawable.ic_location_off, words(R.string.watch_waiting_for_gps)), sign())
    }

    @Test
    fun theFinishByItsNameNotByCoordinates() {
        follow(null)
        fun name(point: Navigator.Point?): String {
            `when`(navigator.destination).thenReturn(point)
            return (Outing.of(navigator) as Outing.Route).name
        }
        assertEquals("", name(null))
        assertEquals("Kreuzbergl", name(Navigator.Point("Kreuzbergl", 46.63, 14.29)))
        assertEquals("", name(Navigator.Point(coordinatesText(46.63, 14.29), 46.63, 14.29)))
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
