package app.organicmaps.wear.route

import android.app.Application
import android.location.Location
import android.os.Build
import android.os.Looper
import androidx.test.core.app.ApplicationProvider
import java.util.concurrent.Executor
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config

/**
 * Review 8 follow-up: the providers may not fill the height above the sea; the platform's converter does, off the main
 * thread. The positions come back in order, with the ellipsoid's height when it cannot.
 */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class SeaLevelTest {
    // Runs what it is given when asked: the background's queue.
    private class Queue : Executor {
        val tasks = ArrayDeque<Runnable>()

        override fun execute(command: Runnable) {
            tasks.addLast(command)
        }

        fun runAll() {
            while (tasks.isNotEmpty()) tasks.removeFirst().run()
        }
    }

    private fun location(altitude: Double) = Location("gps").apply {
        this.altitude = altitude
        verticalAccuracyMeters = 6f
    }

    @Test
    fun filledOffTheMainThreadInOrder() {
        val background = Queue()
        val converted = mutableListOf<Double>()
        val seaLevel =
            SeaLevel(
                convert = {
                    converted += it.altitude
                    it.mslAltitudeMeters = it.altitude - 47
                },
                background = background,
                main = Executor { it.run() },
                sdk = Build.VERSION_CODES.UPSIDE_DOWN_CAKE,
            )
        val heights = mutableListOf<Double>()
        val given = location(547.0)
        seaLevel.fill(given) { heights += Workout.gpsHeight(it).first }
        seaLevel.fill(location(548.0)) { heights += Workout.gpsHeight(it).first }
        assertTrue("Nothing on the caller's thread", heights.isEmpty())
        background.runAll()
        assertEquals(listOf(500.0, 501.0), heights)
        assertEquals(listOf(547.0, 548.0), converted)
        // A copy is filled: the app's own position is read on the main thread meanwhile.
        assertFalse(given.hasMslAltitude())
    }

    @Test
    fun ellipsoidWhenItCannotAndNotConvertedTwice() {
        val background = Queue()
        var calls = 0
        val seaLevel =
            SeaLevel(
                convert = {
                    ++calls
                    error("no geoid data")
                },
                background = background,
                main = Executor { it.run() },
                sdk = Build.VERSION_CODES.UPSIDE_DOWN_CAKE,
            )
        val heights = mutableListOf<Double>()
        seaLevel.fill(location(547.0)) { heights += Workout.gpsHeight(it).first }
        val told = location(547.0).apply { mslAltitudeMeters = 500.0 }
        seaLevel.fill(told) { heights += Workout.gpsHeight(it).first }
        background.runAll()
        assertEquals(listOf(547.0, 500.0), heights)
        assertEquals(1, calls)
    }

    /** Run report W8: a position without a height above the ellipsoid is not converted, and logs nothing. */
    @Test
    fun noConversionWithoutAltitude() {
        val background = Queue()
        var calls = 0
        val seaLevel =
            SeaLevel(
                convert = { ++calls },
                background = background,
                main = Executor { it.run() },
                sdk = Build.VERSION_CODES.UPSIDE_DOWN_CAKE,
            )
        var came = false
        seaLevel.fill(Location("network")) { came = true }
        background.runAll()
        assertTrue(came)
        assertEquals(0, calls)
    }

    /** Review 8, follow-up 2: its thread ends with its navigator. */
    @Test
    fun closedWithItsNavigator() {
        val executor = java.util.concurrent.Executors.newSingleThreadExecutor()
        SeaLevel({}, executor, Executor { it.run() }).close()
        assertTrue(executor.isShutdown)
    }

    @Test
    fun beforeApi34AsItCame() {
        val seaLevel =
            SeaLevel(
                convert = { error("not called") },
                background = { error("not used") },
                main = { error("not used") },
                sdk = Build.VERSION_CODES.TIRAMISU,
            )
        var height = 0.0
        seaLevel.fill(location(547.0)) { height = it.altitude }
        assertEquals(547.0, height, 0.0)
    }

    /** The platform's converter, with its geoid's data as Robolectric runs it: in Carinthia the sea is 47 m lower. */
    @Test
    fun platformConverter() {
        val seaLevel = SeaLevel.of(ApplicationProvider.getApplicationContext<Application>(), Executor { it.run() })
        var height = Double.NaN
        val carinthia =
            location(547.0).apply {
                latitude = 46.62
                longitude = 14.30
            }
        seaLevel.fill(carinthia) { height = Workout.gpsHeight(it).first }
        shadowOf(Looper.getMainLooper()).idle()
        assertEquals(500.0, height, 2.0)
    }
}
