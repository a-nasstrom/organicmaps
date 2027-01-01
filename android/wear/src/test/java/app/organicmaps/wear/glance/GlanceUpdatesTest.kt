package app.organicmaps.wear.glance

import app.organicmaps.wear.route.FaceContent
import app.organicmaps.wear.route.Guide
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.RouteRecovery
import app.organicmaps.wear.route.RouteType
import app.organicmaps.wear.route.Workout
import java.time.Duration
import org.junit.Assert.assertEquals
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.mockito.Mockito.mock
import org.mockito.Mockito.`when`
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import org.robolectric.shadows.ShadowSystemClock

/** How often the system is told of something new for the watch face and the tile. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class GlanceUpdatesTest {
    private var faces = 0
    private var tiles = 0
    private val workout = mock(Workout::class.java).also {
        `when`(it.type).thenReturn(RouteType.PEDESTRIAN)
        `when`(it.values).thenReturn(Workout.Values())
    }
    private val navigator = mock(Navigator::class.java).also {
        `when`(it.workout).thenReturn(workout)
        `when`(it.guide).thenReturn(mock(Guide::class.java))
        `when`(it.recovery).thenReturn(mock(RouteRecovery::class.java))
        `when`(it.type).thenReturn(RouteType.PEDESTRIAN)
        `when`(it.phase).thenReturn(Navigator.Phase.IDLE)
    }
    private val updates = GlanceUpdates(navigator, { faces++ }, { tiles++ })

    @Before
    fun launched() {
        assertSent(1, 1)
        faces = 0
        tiles = 0
    }

    private fun follow(isOn: Boolean) {
        `when`(navigator.phase).thenReturn(if (isOn) Navigator.Phase.NAVIGATING else Navigator.Phase.IDLE)
        `when`(workout.isRunning).thenReturn(isOn)
    }

    /** What is left of the way takes this much longer after [seconds]. */
    private fun later(seconds: Long, arrival: Double) {
        ShadowSystemClock.advanceBy(Duration.ofSeconds(seconds))
        `when`(navigator.arrivalSeconds).thenReturn(arrival)
        updates.update()
    }

    private fun assertSent(faces: Int, tiles: Int) = assertEquals(faces to tiles, this.faces to this.tiles)

    @Test
    fun nothingAtRest() {
        repeat(3) { later(3600, 0.0) }
        assertSent(0, 0)
    }

    @Test
    fun onlyTheStartAndTheEndWhenNotThere() {
        follow(true)
        later(0, 600.0)
        assertSent(1, 1)
        repeat(5) { later(600, 600.0 * it) }
        assertSent(1, 1)
        follow(false)
        later(1, 0.0)
        assertSent(2, 2)
    }

    @Test
    fun eachAtItsOwnPace() {
        follow(true)
        later(0, 600.0)
        updates.face.asked()
        updates.tile.asked()
        later(10, 1200.0)
        assertSent(1, 1)
        later(20, 1200.0)
        assertSent(1, 2)
        later(300, 1200.0)
        assertSent(2, 2)
    }

    @Test
    fun theSameIsKeptAlive() {
        follow(true)
        later(0, 600.0)
        updates.face.asked()
        later(300, 600.0)
        assertSent(1, 1)
        later(300, 600.0)
        assertSent(2, 1)
    }

    @Test
    fun theArrivalAtOnceAfterAPauseOfAnyKind() {
        follow(true)
        later(0, 600.0)
        updates.face.asked()
        pause(Workout.WorkoutPause.BY_ITSELF)
        later(10, 1200.0)
        assertSent(1, 1)
        pause(null)
        later(10, 1200.0)
        assertSent(2, 1)
        pause(Workout.WorkoutPause.BY_USER)
        later(10, 1200.0)
        assertSent(3, 1)
        pause(null)
        later(10, 1200.0)
        assertSent(4, 1)
    }

    private fun pause(by: Workout.WorkoutPause?) {
        `when`(workout.isPaused).thenReturn(by != null)
        `when`(workout.pause).thenReturn(by)
    }

    @Test
    fun theSystemGetsWhatIsNow() {
        assertEquals(FaceContent.Rest, updates.tile.asked())
        `when`(workout.isRunning).thenReturn(true)
        `when`(workout.isFree).thenReturn(true)
        assertEquals(FaceContent.Recording(RouteType.PEDESTRIAN), updates.tile.asked())
    }
}
