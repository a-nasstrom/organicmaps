package app.organicmaps.wear.ui

import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.DpOffset
import androidx.compose.ui.unit.dp
import kotlin.math.PI
import kotlin.math.asin
import kotlin.math.atan2
import kotlin.math.hypot
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/** The menu and "my position" at the top of the map, on screens of 192 to 240 dp and a square one of 180 dp. */
class TopPlacesTest {
    private val rounds = listOf(192, 204, 213, 225, 240)

    @Test
    fun theTargetsAreWholeOnTheScreen() {
        for (size in rounds) {
            val places = round(size)
            for (at in listOf(places.left, places.right)) {
                assertTrue("$size", fromMiddle(at, size) + TARGET / 2 <= size / 2f + EPS)
            }
        }
        val square = TopPlaces(180.dp, 180.dp, isRound = false, TARGET.dp, CIRCLE.dp)
        assertEquals(DpOffset(156.dp, 24.dp), square.right)
        assertEquals(DpOffset(24.dp, 24.dp), square.left)
    }

    @Test
    fun whatIsDrawnIsNearTheEdge() {
        for (size in rounds) {
            val places = round(size)
            val circle = places.right + places.rightShift
            assertEquals("$size", size / 2f - GAP, fromMiddle(circle, size) + CIRCLE / 2, EPS)
            // Within its target.
            assertTrue(hypot(places.rightShift.x.value, places.rightShift.y.value) + CIRCLE / 2 <= TARGET / 2)
        }
    }

    // A notice there, of two lines (38 dp), leaves the arrow of a position in the middle seen.
    @Test
    fun whatIsUnderTheButtonsLeavesTheMiddleFree() {
        for (size in rounds) {
            val places = round(size)
            val bottom = (places.right + places.rightShift).y.value + CIRCLE / 2
            assertTrue("$size", places.under.value > bottom)
            assertTrue("$size", places.under.value + NOTICE < size / 2f - ARROW)
        }
    }

    // The menu's and the position's targets share nothing, and three more fit after the position down the rim.
    @Test
    fun threeMoreFitDownTheRim() {
        for (size in rounds) {
            val places = round(size)
            assertTrue("$size", (places.right.x - places.left.x).value >= TARGET - EPS)
            val angle = atan2(places.right.x.value - size / 2f, size / 2f - places.right.y.value)
            val step = 2 * asin(TARGET / 2 / (size / 2f - TARGET / 2))
            assertTrue("$size", angle <= PI / 4 + EPS && angle + 3 * step < PI)
        }
    }

    private fun round(size: Int) = TopPlaces(size.dp, size.dp, isRound = true, TARGET.dp, CIRCLE.dp, GAP.dp)

    private fun fromMiddle(at: DpOffset, size: Int): Float = hypot(fromCenter(at.x, size), fromCenter(at.y, size))

    private fun fromCenter(x: Dp, size: Int) = x.value - size / 2f

    private companion object {
        const val TARGET = 48f
        const val CIRCLE = 32f
        const val GAP = 4f
        const val EPS = 0.01f
        const val NOTICE = 38f
        const val ARROW = 8f
    }
}
