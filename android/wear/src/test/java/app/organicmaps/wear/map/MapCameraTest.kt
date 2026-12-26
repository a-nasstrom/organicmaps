package app.organicmaps.wear.map

import androidx.compose.ui.geometry.Offset
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.sin
import kotlin.math.tan
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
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
        val camera = MapCamera(42.5, 1.52, 17.0, heading = 123.0, centerOffsetYPx = 96f, tilt = tilt(30.0))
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

    // As wearable::Tilt gives them on a screen of 384 pixels.
    private fun tilt(degrees: Double): MapTilt {
        val pitch = Math.toRadians(degrees)
        val matrix = doubleArrayOf(1.0, 0.0, 0.0, 0.0, cos(pitch), 0.0, 0.0, -sin(pitch) / 384, 1.0)
        val inverse = doubleArrayOf(1.0, 0.0, 0.0, 0.0, 1 / cos(pitch), 0.0, 0.0, tan(pitch) / 384, 1.0)
        return MapTilt(degrees, matrix, inverse)
    }

    @Test
    fun leavingTheFollowingKeepsTheMiddle() {
        for (degrees in listOf(0.0, 25.0, 30.0)) {
            for (heading in listOf(0.0, 90.0, 180.0)) {
                val following = MapCamera(42.5, 1.52, 17.0, heading, 61f, 83f, tilt(degrees))
                // MapModel.stopFollowing, then a place slid to a point of the map (MapFit.keepFocusClear).
                val middle = following.fromScreen(192f, 192f, 384, 384, tileSize)
                val left = following.centered().copy(lat = middle[0], lon = middle[1])
                val seen = following.toScreen(left.lat, left.lon, 384, 384, tileSize)
                assertEquals(192f, seen[0], 0.5f)
                assertEquals(192f, seen[1], 0.5f)
                val place = following.fromScreen(265f, 90f, 384, 384, tileSize)
                val slid = left.showing(place[0] to place[1], 232f, 162f, 384, 384, tileSize)
                val shown = slid.toScreen(place[0], place[1], 384, 384, tileSize)
                assertEquals(232f, shown[0], 0.5f)
                assertEquals(162f, shown[1], 0.5f)
            }
        }
    }

    @Test
    fun aSlideFromTheFollowingIsOneSmoothMove() {
        for (degrees in listOf(0.0, 25.0, 30.0)) {
            for (heading in listOf(0.0, 90.0, 272.0)) {
                val tilt = tilt(degrees)
                val following = MapCamera(42.5, 1.52, 17.0, heading, 0f, 83f, tilt)
                val place = following.fromScreen(265f, 90f, 384, 384, tileSize)
                // MapModel.slideTo: the place comes to the middle.
                val end = following.centered().showing(place[0] to place[1], 192f, 192f, 384, 384, tileSize)
                val view = FollowedView.at(heading, doubleArrayOf(0.5, 0.5 + 83.0 / 384), 384, 384)
                val slide = Slide(following.lat to following.lon, view, end.lat to end.lon, 0)
                var last = floatArrayOf(265f, 90f)
                for (now in 0L..352L step 16) {
                    val share = slide.share(now)
                    val (lat, lon) = checkNotNull(slide.center(share))
                    val camera = slide.view.toward(Offset.Zero, share).camera(lat, lon, 17.0, tilt)
                    assertEquals(heading, camera.heading, 0.0)
                    val point = camera.toScreen(place[0], place[1], 384, 384, tileSize)
                    // Eased out: the first frames go the farthest, never at once.
                    val step = hypot(point[0] - last[0], point[1] - last[1])
                    assert(if (now == 0L) step < 0.5f else step < 32f) { "$degrees $heading $now: $step" }
                    last = point
                }
                assertEquals(192f, last[0], 0.5f)
                assertEquals(192f, last[1], 0.5f)
            }
        }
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
    fun theLeanedMapStaysUnderTheFinger() {
        for (degrees in listOf(0.0, 12.0, 25.0, 30.0)) {
            for (heading in listOf(0.0, 70.0)) {
                var camera = MapCamera(42.5, 1.52, 15.0, heading, 0f, 60f, tilt(degrees))
                var finger = 60f to 300f
                val under = camera.fromScreen(finger.first, finger.second, 384, 384, tileSize)
                // Up the screen, where the leaned map is smaller, and across it.
                repeat(20) {
                    val from = camera.fromScreen(finger.first, finger.second, 384, 384, tileSize)
                    finger = finger.first + 12f to finger.second - 13f
                    camera =
                        camera.showing(from[0] to from[1], finger.first, finger.second, 384, 384, tileSize)
                }
                val shown = camera.toScreen(under[0], under[1], 384, 384, tileSize)
                assertEquals(finger.first, shown[0], 0.5f)
                assertEquals(finger.second, shown[1], 0.5f)
            }
        }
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

    @Test
    fun aSlideBringsTheCenterToItsPlace() {
        val view = FollowedView(30.0, 60f, 40f)
        val mark = Offset(36f, 0f)
        val half = view.toward(mark, 0.5).camera(46.6, 14.3, 15.0, MapTilt.FLAT)
        assertEquals(48f, half.centerOffsetXPx, EPS_PX)
        assertEquals(20f, half.centerOffsetYPx, EPS_PX)
        assertEquals(30.0, half.heading, 0.0)
        assertTrue(view.toward(mark, 1.0).isAt(mark))
        assertFalse(view.isAt(mark))
    }

    @Test
    fun aSlideWithoutAPointLeavesTheCenter() {
        val from = 46.6 to 14.3
        assertNull(Slide(from, FollowedView.NORTH_UP, to = null, start = 0).center(0.5))
        val (lat, lon) = checkNotNull(Slide(from, FollowedView.NORTH_UP, 46.8 to 14.1, start = 0).center(0.5))
        assertEquals(46.7, lat, 1e-9)
        assertEquals(14.2, lon, 1e-9)
    }

    @Test
    fun aFlightWithTheAnimationsReducedIsThereAtOnce() {
        val now = 1_000_000L
        val start = Flights().apply { areAtOnce = true }.start
        assertEquals(17.0 to true, ZoomAnimation(from = 12.0, to = 17.0, start, isByHand = true).at(now))
        assertFalse(ZoomAnimation(from = 12.0, to = 17.0, start = now, isByHand = true).at(now + 100).second)
        assertEquals(1.0, Slide(46.6 to 14.3, FollowedView.NORTH_UP, to = null, start).share(now), 0.0)
    }

    private companion object {
        const val EPS_PX = 0.01f
        const val EPS_DEG = 1e-9
    }
}
