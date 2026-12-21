package app.organicmaps.wear.route

import java.nio.ByteBuffer
import java.nio.ByteOrder
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/** The layout of WearRouter::GetRouteData. */
class RouteDataTest {
    @Test
    fun readsARouteWithEverything() {
        val bytes =
            buffer {
                latLons(42.5f, 1.5f, 42.6f, 1.6f)
                putDouble(1200.0)
                putDouble(900.0)
                latLons(42.4f, 1.4f, 42.5f, 1.5f)
                putDouble(300.0)
                putDouble(240.0)
                putInt(2)
                // Each point's distance, height and climb from the start.
                floats(0f, 1000f, 0f, 1200f, 1050f, 60f)
                putDouble(60.0)
                putDouble(10.0)
                ints(1000, 1050, 2, 3)
                put(1)
                doubles(800.0, 400.0)
                doubles(1200.0)
                // The route's and the approach's time with the rests.
                putDouble(1250.0)
            }
        val route = RouteData.read(bytes)!!
        assertArrayEquals(floatArrayOf(42.5f, 1.5f, 42.6f, 1.6f), route.line, 0f)
        assertEquals(1200.0, route.distanceMeters, 0.0)
        assertEquals(900.0, route.timeSeconds, 0.0)
        assertArrayEquals(floatArrayOf(42.4f, 1.4f, 42.5f, 1.5f), route.approach.line, 0f)
        assertEquals(300.0, route.approach.distanceMeters, 0.0)
        assertEquals(240.0, route.approach.timeSeconds, 0.0)
        val elevation = route.elevation!!
        assertArrayEquals(floatArrayOf(0f, 1200f), elevation.distances, 0f)
        assertArrayEquals(floatArrayOf(1000f, 1050f), elevation.altitudes, 0f)
        assertArrayEquals(floatArrayOf(0f, 60f), elevation.cumAscents, 0f)
        assertEquals(1200f, elevation.length, 0f)
        assertEquals(60.0, elevation.ascent, 0.0)
        assertEquals(10.0, elevation.descent, 0.0)
        assertEquals(
            listOf(1000, 1050, 2, 3),
            elevation.run {
                listOf(minAltitude, maxAltitude, hikingGrade, cyclingGrade)
            },
        )
        assertEquals(Composition(listOf(800.0, 400.0), listOf(1200.0)), route.composition)
        assertEquals(1250.0, route.arrivalSeconds, 0.0)
    }

    @Test
    fun rulerHasNoApproachHeightsOrSurfaces() {
        val bytes =
            buffer {
                latLons(42.5f, 1.5f, 42.6f, 1.6f)
                putDouble(500.0)
                putDouble(0.0)
                latLons()
                putDouble(0.0)
                putDouble(0.0)
                putInt(0)
                putDouble(0.0)
                putDouble(0.0)
                ints(0, 0, 0, 0)
                put(0)
                putDouble(500.0)
            }
        val route = RouteData.read(bytes)
        assertNotNull(route)
        assertTrue(route!!.approach.line.isEmpty())
        assertNull(route.elevation)
        assertNull(route.composition)
    }

    @Test
    fun noRouteIsNull() = assertNull(RouteData.read(ByteArray(0)))

    /** The codes cross to the core as WatchRouteType, the ordinals as MWMWatchRouteResult. */
    @Test
    fun ordinalsMatchTheCore() {
        assertEquals(
            listOf("PEDESTRIAN" to 0, "BICYCLE" to 1, "RULER" to 4),
            RouteType.entries.map { it.name to it.code },
        )
        assertEquals(RouteType.entries.toSet(), RouteType.PICKER_ORDER.toSet())
        // The car's and public transport's codes, kept by an older version, are no ways of travel any more.
        assertNull(RouteType.of(2))
        assertNull(RouteType.of(3))
        assertEquals(RouteType.RULER, RouteType.of(4))
        // Every failure tells why, except the user's own cancel.
        val silent = RouteResult.entries.filter { it.messageKey == null }
        assertEquals(listOf(RouteResult.SUCCESS, RouteResult.CANCELLED), silent)
    }

    private fun buffer(fill: ByteBuffer.() -> Unit): ByteArray {
        val buffer = ByteBuffer.allocate(BUFFER_SIZE).order(ByteOrder.LITTLE_ENDIAN)
        buffer.fill()
        return buffer.array().copyOf(buffer.position())
    }

    private fun ByteBuffer.floats(vararg values: Float) = values.forEach { putFloat(it) }

    private fun ByteBuffer.ints(vararg values: Int) = values.forEach { putInt(it) }

    /** With its count, as a section of the composition. */
    private fun ByteBuffer.doubles(vararg values: Double) {
        putInt(values.size)
        values.forEach { putDouble(it) }
    }

    private fun ByteBuffer.latLons(vararg values: Float) {
        putInt(values.size / 2)
        floats(*values)
    }

    private companion object {
        const val BUFFER_SIZE = 512
    }
}
