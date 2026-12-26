package app.organicmaps.wear.ui

import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.DpOffset
import androidx.compose.ui.unit.dp
import kotlin.math.hypot
import kotlin.math.sqrt
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/** The buttons around the bar at the bottom of the map, on screens of 192 to 240 dp and a square one of 180 dp. */
class BottomPlacesTest {
    private val rounds = listOf(192, 204, 213, 225, 240)

    @Test
    fun theArrowsAreWholeAtTheSides() {
        for (size in rounds) {
            val places = round(size)
            for (place in listOf(places.previous(), places.next)) {
                assertEquals("$size", size / 2f, length(place.target) + TARGET / 2, EPS)
                assertEquals("$size", size / 2f - GAP, length(place.target + place.shift) + CIRCLE / 2, EPS)
            }
            assertEquals(-places.next.target.x.value, places.previous().target.x.value, EPS)
        }
        assertEquals(66f, square.next.target.x.value, EPS)
        assertEquals(-66f, square.previous().target.x.value, EPS)
    }

    // The targets of the button at the top, of the arrow and of the start share nothing.
    @Test
    fun theArrowsAreApartFromTheOtherButtons() {
        for (size in rounds) {
            val places = round(size)
            val top = TopPlaces(size.dp, size.dp, isRound = true, TARGET.dp, CIRCLE.dp, GAP.dp).right
            val middle = DpOffset((size / 2).dp, (size / 2).dp)
            assertTrue("$size", length(places.next.target - (top - middle)) >= TARGET - EPS)
            assertTrue("$size", length(places.start - places.next.target) >= TARGET - EPS)
        }
        val top = TopPlaces(180.dp, 180.dp, isRound = false, TARGET.dp, CIRCLE.dp, GAP.dp).right.y - 90.dp
        // On a square one they are a dp or two short of it.
        assertTrue((square.next.target.y - top).value >= TARGET - 2)
        assertTrue((square.start.y - square.next.target.y).value >= TARGET - 2)
    }

    @Test
    fun thePreviousIsRightOfThePanel() {
        for (size in rounds) {
            val panel = (size * 0.32f).dp
            val place = round(size).previous(panel)
            val edge = panel - (size / 2f).dp
            assertEquals("$size", edge.value, place.target.x.value - TARGET / 2, EPS)
            assertEquals("$size", edge.value + GAP, (place.target + place.shift).x.value - CIRCLE / 2, EPS)
            assertEquals("$size", round(size).next.target.y, place.target.y)
        }
    }

    // The bar's lines end where the chord is as wide as they are, and the start is over the strip of a square screen.
    @Test
    fun theBarIsAsHighAsItsLinesNeed() {
        for (size in rounds) {
            val radius = size / 2f
            val under = lensHeight(size.dp, isRound = true, lines = 2) - lensHeight(size.dp, isRound = true, lines = 1)
            assertTrue("$size", under > 0.dp)
            val empty = lensHeight(size.dp, isRound = true, lines = 0).value - 5
            val half = sqrt(radius * radius - (radius - empty) * (radius - empty))
            assertEquals("$size", size * 0.52f, half * 2, 0.1f)
        }
        val strip = 90.dp - lensHeight(180.dp, isRound = false, lines = 2)
        assertTrue(square.start.y + RIM_BUTTON / 2 <= strip)
    }

    private val square = BottomPlaces(180.dp, isRound = false, TARGET.dp, CIRCLE.dp, GAP.dp)

    private fun round(size: Int) = BottomPlaces(size.dp, isRound = true, TARGET.dp, CIRCLE.dp, GAP.dp)

    private fun length(at: DpOffset): Float = hypot(dp(at.x), dp(at.y))

    private fun dp(length: Dp) = length.value

    private companion object {
        const val TARGET = 48f
        const val CIRCLE = 32f
        const val GAP = 4f
        const val EPS = 0.01f
    }
}
