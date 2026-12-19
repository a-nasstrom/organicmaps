package app.organicmaps.wear.route

import kotlin.math.abs
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class FollowedRouteTest {
    @get:Rule
    val folder = TemporaryFolder()

    @Test
    fun isReadBackAsWritten() {
        val file = folder.newFile("workout.route")
        val line = floatArrayOf(46.62f, 14.30f, 46.63f, 14.31f, 46.64f, 14.32f)
        FollowedRoute(RouteType.BICYCLE, "Ridge", line).write(file)
        val read = FollowedRoute.read(file)
        assertEquals(RouteType.BICYCLE, read?.type)
        assertEquals("Ridge", read?.name)
        assertArrayEquals(line, read?.latLons, 0f)
    }

    @Test
    fun noneWithoutAFileOrALine() {
        assertNull(FollowedRoute.read(folder.root.resolve("none")))
        val broken = folder.newFile("broken")
        broken.writeBytes(byteArrayOf(1, 2, 3))
        assertNull(FollowedRoute.read(broken))
        val point = folder.newFile("point")
        FollowedRoute(RouteType.PEDESTRIAN, "", floatArrayOf(1f, 2f)).write(point)
        assertNull(FollowedRoute.read(point))
    }

    /** Taken again mid-way: from the point nearest to the user, not back to the start; at the finish its last step. */
    @Test
    fun goesOnFromTheNearestPoint() {
        val line = floatArrayOf(0f, 0f, 0f, 1f, 0f, 2f, 0f, 3f)
        val route = FollowedRoute(RouteType.PEDESTRIAN, "", line)

        fun from(lon: Double) = route.fromNearest { _, pointLon -> abs(pointLon - lon).toFloat() }
        assertArrayEquals(floatArrayOf(0f, 2f, 0f, 3f), from(2.1), 0f)
        assertArrayEquals(line, from(-5.0), 0f)
        assertArrayEquals(floatArrayOf(0f, 2f, 0f, 3f), from(9.0), 0f)
    }
}
