package app.organicmaps.wear

import android.Manifest
import android.app.Application
import android.content.Intent
import androidx.test.core.app.ApplicationProvider
import app.organicmaps.wear.core.SessionNative
import app.organicmaps.wear.map.MapModel
import app.organicmaps.wear.map.MapRenderer
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.TurnTaps
import app.organicmaps.wear.route.VoiceGuide
import app.organicmaps.wear.route.WayDone
import app.organicmaps.wear.route.Workout
import app.organicmaps.wear.route.WorkoutKind
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.mockito.ArgumentMatchers.anyInt
import org.mockito.Mockito.RETURNS_DEFAULTS
import org.mockito.Mockito.mock
import org.mockito.Mockito.mockStatic
import org.mockito.Mockito.mockingDetails
import org.mockito.Mockito.`when`
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config

/** What a tile or the watch face may ask the app for, and what comes of it. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35], instrumentedPackages = ["app.organicmaps.wear.core"])
class EntryTest {
    private val app = ApplicationProvider.getApplicationContext<Application>()
    private val native =
        mockStatic(SessionNative::class.java) { call ->
            when (call.method.name) {
                "nativeStartKind" -> WorkoutKind.RIDE.code
                "nativeCountdownStep" -> DoubleArray(4) { 1.0 }
                else -> RETURNS_DEFAULTS.answer(call)
            }
        }
    private val workout = mock(Workout::class.java).also { `when`(it.way).thenReturn(WayDone()) }
    private var retry: (() -> Unit)? = null
    private val navigator =
        Navigator(
            app,
            mock(MapRenderer::class.java),
            mock(MapModel::class.java),
            mock(TurnTaps::class.java),
            mock(VoiceGuide::class.java),
            workout,
        ).apply { onLocationNeeded = { retry = it } }

    @Before
    fun allowLocation() = shadowOf(app).grantPermissions(Manifest.permission.ACCESS_FINE_LOCATION)

    @After
    fun closeMocks() = native.close()

    private fun begun() = mockingDetails(workout).invocations.count { it.method.name == "begin" }

    @Test
    fun onlyWhatIsKnownAndOnce() {
        val intent = Intent().putExtra(Entry.EXTRA, "WALK")
        assertEquals(Entry.WALK, Entry.of(intent))
        assertNull(Entry.of(Intent()))
        assertNull(Entry.of(Intent().putExtra(Entry.EXTRA, "STOP")))
        assertNull(Entry.of(Intent().putExtra(Entry.EXTRA, 1)))
        // A link only brings the map up, whatever comes with it.
        assertNull(Entry.of(Intent(Intent.ACTION_VIEW).putExtra(Entry.EXTRA, "WALK")))
        // The recent apps open the task again by the intent it began with.
        assertNull(Entry.of(intent.addFlags(Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY)))
    }

    @Test
    fun atRestARecordingOfItsKind() {
        val kinds = Entry.entries.map { it.kind(navigator) }
        assertEquals(listOf(WorkoutKind.WALK, WorkoutKind.RIDE, WorkoutKind.RIDE, null), kinds)
    }

    @Test
    fun theKindChosenOnTheTileIsKeptForTheNext() {
        native.`when`<Int> { SessionNative.nativeStartKind(anyInt()) }.thenAnswer { it.arguments[0] }

        fun open(entry: Entry): WorkoutKind {
            navigator.startWorkout(entry.kind(navigator)!!, entry.isChoice, alwaysCountsDown = true)
            navigator.countdown.cancel()
            return navigator.startKind
        }
        assertEquals(WorkoutKind.RIDE, open(Entry.RIDE))
        assertEquals(WorkoutKind.RIDE, open(Entry.RECORD))
        assertEquals(WorkoutKind.WALK, open(Entry.WALK))
        assertEquals(listOf(Entry.WALK, Entry.RIDE), Entry.entries.filter { it.isChoice })
    }

    @Test
    fun anOutingIsOnlySeen() {
        `when`(workout.isRunning).thenReturn(true)
        assertTrue(Entry.entries.all { it.kind(navigator) == null })
    }

    @Test
    fun theCountdownIsOnlySeen() {
        navigator.startWorkout(WorkoutKind.WALK, alwaysCountsDown = true)
        assertTrue(navigator.countdown.isRunning)
        assertTrue(Entry.entries.all { it.kind(navigator) == null })
    }

    /** With the setting off too: a touch of the watch face by accident can be called off. */
    @Test
    fun alwaysCountedDownTo() {
        navigator.startWorkout(WorkoutKind.WALK, alwaysCountsDown = true)
        assertEquals(0, begun())
        navigator.countdown.cancel()
        assertEquals(0, begun())
        navigator.startWorkout(WorkoutKind.WALK)
        assertFalse(navigator.countdown.isRunning)
        assertEquals(1, begun())
    }

    @Test
    fun countedDownToOnceTheLocationIsGiven() {
        shadowOf(app).denyPermissions(Manifest.permission.ACCESS_FINE_LOCATION)
        navigator.startWorkout(WorkoutKind.WALK, alwaysCountsDown = true)
        assertFalse(navigator.countdown.isRunning)
        allowLocation()
        checkNotNull(retry).invoke()
        assertTrue(navigator.countdown.isRunning)
        assertEquals(0, begun())
    }
}
