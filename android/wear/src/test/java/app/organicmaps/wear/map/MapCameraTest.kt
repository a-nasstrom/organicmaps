package app.organicmaps.wear.map

import kotlin.math.cos
import kotlin.math.sin
import kotlin.math.tan
import org.junit.Assert.assertEquals
import org.junit.Test

class MapCameraTest {
    private val tileSize = 512

    @Test
    fun centerIsAtTheAnchor() {
        val camera = MapCamera(42.5, 1.52, 15.0, heading = 30.0, centerOffsetXPx = 60f, centerOffsetYPx = 40f)
        val point = camera.toScreen(42.5, 1.52, 384, 384, tileSize)
        assertEquals(252f, point[0], EPS_PX)
        assertEquals(232f, point[1], EPS_PX)
    }

    @Test
    fun screenAndMapRoundTrip() {
        val camera = MapCamera(42.5, 1.52, 15.5, heading = 123.0, centerOffsetXPx = 61f, centerOffsetYPx = 30f)
        for ((x, y) in listOf(0f to 0f, 384f to 0f, 100f to 300f, 384f to 384f)) {
            val point = camera.fromScreen(x, y, 384, 384, tileSize)
            val back = camera.toScreen(point[0], point[1], 384, 384, tileSize)
            assertEquals(x, back[0], EPS_PX)
            assertEquals(y, back[1], EPS_PX)
        }
    }

    @Test
    fun tiltedScreenAndMapRoundTrip() {
        // As wearable::Tilt gives them for 30 degrees on a screen of 384 pixels.
        val pitch = Math.toRadians(30.0)
        val matrix = doubleArrayOf(1.0, 0.0, 0.0, 0.0, cos(pitch), 0.0, 0.0, -sin(pitch) / 384, 1.0)
        val inverse = doubleArrayOf(1.0, 0.0, 0.0, 0.0, 1 / cos(pitch), 0.0, 0.0, tan(pitch) / 384, 1.0)
        val tilt = MapTilt(30.0, matrix, inverse)
        val camera = MapCamera(42.5, 1.52, 17.0, heading = 123.0, centerOffsetYPx = 96f, tilt = tilt)
        for ((x, y) in listOf(0f to 0f, 384f to 0f, 100f to 300f, 384f to 384f)) {
            val point = camera.fromScreen(x, y, 384, 384, tileSize)
            val back = camera.toScreen(point[0], point[1], 384, 384, tileSize)
            assertEquals(x, back[0], EPS_PX)
            assertEquals(y, back[1], EPS_PX)
        }
        // The position keeps its place; what is ahead is nearer to it than on the flat map.
        val center = camera.toScreen(42.5, 1.52, 384, 384, tileSize)
        assertEquals(192f, center[0], EPS_PX)
        assertEquals(288f, center[1], EPS_PX)
        val flat = camera.copy(tilt = MapTilt.FLAT)
        val ahead = flat.fromScreen(192f, 0f, 384, 384, tileSize)
        assert(camera.toScreen(ahead[0], ahead[1], 384, 384, tileSize)[1] > 50f)
    }

    @Test
    fun eastIsRightAndNorthIsUpWhenNorthUp() {
        val camera = MapCamera(0.0, 0.0, 10.0)
        val east = camera.toScreen(0.0, 0.01, 200, 200, tileSize)
        val north = camera.toScreen(0.01, 0.0, 200, 200, tileSize)
        assert(east[0] > 100f)
        assertEquals(100f, east[1], EPS_PX)
        assert(north[1] < 100f)
        assertEquals(100f, north[0], EPS_PX)
    }

    @Test
    fun headingEastPutsEastUp() {
        // Heading 90: the east is at the top of the screen.
        val camera = MapCamera(0.0, 0.0, 10.0, heading = 90.0)
        val east = camera.toScreen(0.0, 0.01, 200, 200, tileSize)
        assertEquals(100f, east[0], EPS_PX)
        assert(east[1] < 100f)
    }

    @Test
    fun draggingMovesTheMapWithTheFinger() {
        val camera = MapCamera(42.5, 1.52, 15.0, heading = 45.0, centerOffsetXPx = 61f, centerOffsetYPx = 30f)
        val dragged = camera.dragged(50f, -20f, tileSize)
        // The point at the center's place goes where the finger took it.
        val point = dragged.toScreen(camera.lat, camera.lon, 384, 384, tileSize)
        assertEquals(192f + 61f + 50f, point[0], EPS_PX)
        assertEquals(192f + 30f - 20f, point[1], EPS_PX)
    }

    @Test
    fun zoomStaysInTheCoresRange() {
        val camera = MapCamera(0.0, 0.0, 18.5)
        assertEquals(MapCamera.MAX_ZOOM, camera.zoomedBy(2.0).zoom, 0.0)
        assertEquals(MapCamera.MIN_ZOOM, camera.zoomedBy(-30.0).zoom, 0.0)
    }

    @Test
    fun anglesTurnTheShortestWay() {
        assertEquals(20.0, MapCamera.angleDifference(350.0, 10.0), EPS_DEG)
        assertEquals(-20.0, MapCamera.angleDifference(10.0, 350.0), EPS_DEG)
        assertEquals(-180.0, MapCamera.angleDifference(0.0, 180.0), EPS_DEG)
    }

    private companion object {
        const val EPS_PX = 0.01f
        const val EPS_DEG = 1e-9
    }
}
