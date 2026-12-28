package app.organicmaps.wear.map

import android.graphics.Color
import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.math.abs
import org.junit.Assert.assertEquals
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode

@RunWith(RobolectricTestRunner::class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(sdk = [35])
class TileRasterizerTest {
    /** The bands of the trails: one paleness where they cross too, nothing changed beside them. */
    @Test
    fun bandsAreEvenlyPale() {
        val rasterizer = TileRasterizer()
        // Two tiles: what was under the first one's bands does not get to the second.
        for (background in listOf(0xFF204060.toInt(), 0xFFFFFFFF.toInt())) {
            val tile = rasterizer.rasterize(tileOfTwoBands(background))
            val pale = tile.getPixel(5, 20)
            assertNear(mix(0xFFFF0000.toInt(), background, 0.6f), pale)
            assertNear(pale, tile.getPixel(20, 5))
            assertNear(pale, tile.getPixel(20, 20))
            assertNear(background, tile.getPixel(5, 5))
            assertNear(background, tile.getPixel(60, 60))
        }
    }

    /** As WriteDisplayList of WearMap.cpp. */
    private fun tileOfTwoBands(background: Int): ByteArray {
        val buffer = ByteBuffer.allocate(256).order(ByteOrder.LITTLE_ENDIAN)
        buffer.putInt(background).putInt(64).putInt(1)
        buffer.put(3).putFloat(0.6f)
        for (side in listOf(0f, 0f, 44f, 44f)) buffer.putFloat(side)
        buffer.putInt(2)
        for (points in listOf(listOf(-20f, 20f, 40f, 20f), listOf(20f, -20f, 20f, 40f))) {
            buffer.putInt(0xFFFF0000.toInt()).putFloat(8f).put(1).put(1).putInt(0)
            buffer.putInt(points.size / 2)
            points.forEach(buffer::putFloat)
        }
        return buffer.array()
    }

    private fun mix(over: Int, under: Int, opacity: Float): Int {
        fun channel(of: (Int) -> Int) = (of(over) * opacity + of(under) * (1 - opacity)).toInt()
        return Color.rgb(channel(Color::red), channel(Color::green), channel(Color::blue))
    }

    private fun assertNear(expected: Int, actual: Int) {
        for (channel in listOf<(Int) -> Int>(Color::red, Color::green, Color::blue)) {
            val message = "%08X %08X".format(expected, actual)
            assertEquals(message, 0, abs(channel(expected) - channel(actual)) / 3)
        }
    }
}
