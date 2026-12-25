package app.organicmaps.wear.ui

import kotlin.math.abs
import kotlin.math.hypot
import kotlin.math.max
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class RoundListsTest {
    @Test
    fun aRowInTheMiddleKeepsItsSize() {
        assertEquals(1f, fitInCircle(HALF_WIDTH, -0.2f, 0.2f, 0.2f), 0f)
        assertEquals(1f, fitInCircle(HALF_WIDTH, 0f, 0.4f, 0.2f), 0f)
    }

    @Test
    fun aRowNearTheRimIsWithinTheCircle() {
        for (corner in listOf(0f, 0.1f, 0.2f)) {
            for (step in 0..60) {
                val near = step / 100f
                val scale = fitInCircle(HALF_WIDTH, near, near + HEIGHT, corner)
                if (scale == MIN) continue
                val reach = reach(near, scale, corner)
                assertTrue("$near $corner $reach", reach <= 1.001f)
                // As large as the circle allows.
                if (scale < 1) assertEquals(1f, reach, 0.001f)
            }
        }
    }

    @Test
    fun theTopIsAsTheBottom() {
        for (step in 0..10) {
            val near = step / 10f
            val below = fitInCircle(HALF_WIDTH, near, near + HEIGHT, 0.1f)
            assertEquals(below, fitInCircle(HALF_WIDTH, -near - HEIGHT, -near, 0.1f), 0f)
        }
    }

    @Test
    fun aRowGetsSmallerTowardTheRimWithoutJumps() {
        var last = fitInCircle(HALF_WIDTH, -HEIGHT / 2, HEIGHT / 2)
        for (step in 1..200) {
            val top = -HEIGHT / 2 + step / 100f
            val scale = fitInCircle(HALF_WIDTH, top, top + HEIGHT)
            assertTrue("$top", scale <= last && last - scale < 0.05f)
            last = scale
        }
        assertEquals(MIN, last, 0f)
    }

    @Test
    fun roundCornersAllowAWiderRow() {
        assertTrue(fitInCircle(HALF_WIDTH, 0.4f, 0.8f, 0.2f) > fitInCircle(HALF_WIDTH, 0.4f, 0.8f))
    }

    @Test
    fun aNarrowLineIsNotTouched() {
        assertEquals(1f, fitInCircle(0.3f, 0.6f, 0.8f), 0f)
    }

    // How far from the center the outer corner is: the edge near the center stays in its place.
    private fun reach(near: Float, scale: Float, corner: Float): Float {
        val x = scale * (HALF_WIDTH - corner)
        val y = near + scale * (HEIGHT - corner)
        return max(hypot(x, y) + scale * corner, abs(near))
    }

    private companion object {
        const val HALF_WIDTH = 0.9f
        const val HEIGHT = 0.4f
        const val MIN = 0.5f
    }
}
