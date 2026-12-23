package app.organicmaps.wear.route

import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.math.abs
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class TrailTest {
    /** The layout of WearRouter::FindTrails. */
    @Test
    fun readsTrails() {
        val bytes =
            buffer {
                putInt(1)
                text("Andorra")
                putInt(42)
                text("GR 7 - Andorra")
                putInt(TrailKind.HIKING.ordinal)
                putInt(0xFFFF0000.toInt())
                putDouble(320.0)
            }
        val trail = Trail.readAll(bytes).single()
        assertEquals(Trail("Andorra", 42, "GR 7 - Andorra", TrailKind.HIKING, 0xFFFF0000.toInt(), 320.0), trail)
        // The same trail found from elsewhere.
        assertTrue(trail.isSame(trail.copy(distanceMeters = 10.0)))
    }

    /** The layout of WearRouter::GetTrail, without heights in the maps. */
    @Test
    fun readsAShapeWithoutHeights() {
        val bytes =
            buffer {
                putInt(2)
                latLons(42.5f, 1.5f, 42.6f, 1.6f)
                latLons(42.7f, 1.7f, 42.8f, 1.8f)
                putInt(0)
                repeat(2) { putDouble(0.0) }
                repeat(4) { putInt(0) }
                putDouble(-1.0)
            }
        val shape = TrailShape.read(bytes)!!
        assertEquals(2, shape.lines.size)
        assertArrayEquals(floatArrayOf(42.7f, 1.7f, 42.8f, 1.8f), shape.lines[1], 0f)
        assertNull(shape.elevation)
        assertNull(shape.entryMeters)
        assertNull(TrailShape.read(ByteArray(0)))
    }

    /** The layout of WearRouter::FindLoops. */
    @Test
    fun readsLoops() {
        val bytes =
            buffer {
                putInt(1)
                latLons(42.5f, 1.5f, 42.6f, 1.6f)
                text("Carrer del Valira")
                text("")
                putDouble(5100.0)
                putDouble(413.0)
                putInt(3)
                latLons(42.5f, 1.5f)
            }
        val loop = Loop.readAll(bytes).single()
        assertEquals(listOf("Carrer del Valira", ""), loop.names)
        assertEquals(5100.0, loop.meters, 0.0)
        assertEquals(413.0, loop.ascent, 0.0)
        assertEquals(3, loop.grade)
        assertEquals(2, loop.outline.size)
    }

    @Test
    fun loopSettingsStayWithinBounds() {
        val foot = LoopSettings(length = 60)
        assertEquals(60, foot.longer(1).length)
        assertEquals(59, foot.longer(-1).length)
        assertEquals(1, LoopSettings(length = 1).longer(-1).length)
        val bicycle = foot.copy(length = 2).by(RouteType.BICYCLE)
        assertEquals(5, bicycle.length)
        assertEquals(10, bicycle.longer(1).length)
        assertEquals(60, bicycle.copy(length = 200).by(RouteType.PEDESTRIAN).length)
        assertEquals(0, LoopSettings(grade = 0).harder(-1).grade)
        assertEquals(5, LoopSettings(grade = 5).harder(1).grade)
        // Any, north … northwest, any again.
        assertEquals(0, LoopSettings(direction = -1).turned(1).direction)
        assertEquals(7, LoopSettings(direction = -1).turned(-1).direction)
        assertEquals(-1, LoopSettings(direction = 7).turned(1).direction)
    }

    /** The layouts of SessionNative.nativeWayBack and nativeBackChoices. */
    @Test
    fun readsTheWayBackAndItsChoices() {
        val back = WayBack.read(floatArrayOf(46.5f, 14.25f, 2f, 1f, 3f, 1f, 2f, 3f, 4f, 5f, 6f, 7f, 8f))!!
        assertEquals(46.5 to 14.25, back.lat to back.lon)
        assertArrayEquals(intArrayOf(1, 3), back.breaks)
        assertArrayEquals(floatArrayOf(1f, 2f, 3f, 4f, 5f, 6f, 7f, 8f), back.line, 0f)
        // The shortest way: the target only.
        val shortest = WayBack.read(floatArrayOf(46.5f, 14.25f, 0f))!!
        assertEquals(0, shortest.line.size + shortest.breaks.size)
        assertNull(WayBack.read(FloatArray(0)))

        assertEquals(
            listOf(BackChoice(mark = 2, isByTrack = true), BackChoice(mark = 0, isByTrack = false)),
            BackChoice.readAll(doubleArrayOf(2.0, 0.0, 0.0, 1.0)),
        )
        assertEquals(emptyList<BackChoice>(), BackChoice.readAll(DoubleArray(0)))
    }

    private fun buffer(fill: ByteBuffer.() -> Unit): ByteArray {
        val buffer = ByteBuffer.allocate(BUFFER_SIZE).order(ByteOrder.LITTLE_ENDIAN)
        buffer.fill()
        return buffer.array().copyOf(buffer.position())
    }

    private fun ByteBuffer.text(text: String) {
        val bytes = text.toByteArray()
        putInt(bytes.size)
        put(bytes)
    }

    private fun ByteBuffer.latLons(vararg values: Float) {
        putInt(values.size / 2)
        values.forEach { putFloat(it) }
    }

    private companion object {
        const val BUFFER_SIZE = 512
    }
}
