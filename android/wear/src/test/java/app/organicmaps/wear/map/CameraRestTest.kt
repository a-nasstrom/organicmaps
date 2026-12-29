package app.organicmaps.wear.map

import android.os.Looper
import java.time.Duration
import org.junit.Assert.assertEquals
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class CameraRestTest {
    private var rests = 0
    private val camera = CameraRest { ++rests }

    private fun pass(millis: Long) = shadowOf(Looper.getMainLooper()).idleFor(Duration.ofMillis(millis))

    // Drawn anew every frame, as with the compass on, and moved or zoomed by a step each time.
    private fun draw(millis: Long, latStep: Double = 0.0, zoomStep: Double = 0.0) {
        repeat((millis / FRAME_MS).toInt()) {
            camera.setCamera(LAT + it * latStep, LON, ZOOM + it * zoomStep)
            pass(FRAME_MS)
        }
    }

    @Test
    fun turningArrowDoesNotPutTheRestOff() {
        draw(CameraRest.DELAY_MS + FRAME_MS)
        assertEquals(1, rests)

        // Turning on over the same place, there is nothing to look up again.
        draw(3 * CameraRest.DELAY_MS)
        assertEquals(1, rests)
    }

    @Test
    fun movedOrZoomedMapPutsTheRestOff() {
        draw(3 * CameraRest.DELAY_MS, latStep = 0.001)
        draw(3 * CameraRest.DELAY_MS, zoomStep = 0.01)
        assertEquals(0, rests)

        pass(CameraRest.DELAY_MS)
        assertEquals(1, rests)
    }

    @Test
    fun restartedOverTheSamePlace() {
        draw(CameraRest.DELAY_MS + FRAME_MS)
        camera.restart()
        pass(CameraRest.DELAY_MS / 2)
        assertEquals(1, rests)

        pass(CameraRest.DELAY_MS / 2)
        assertEquals(2, rests)
    }

    private companion object {
        const val FRAME_MS = 50L
        const val LAT = 46.05
        const val LON = 14.5
        const val ZOOM = 14.0
    }
}
