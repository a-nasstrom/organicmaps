package app.organicmaps.wear.ui

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class SidePanelViewTest {
    @Test
    fun numberApartFromItsUnit() {
        // The core's distances have the narrow non-breaking space, the speeds of the strings a plain one.
        assertEquals("7.8" to "km", splitUnit("7.8\u202Fkm"))
        assertEquals("12.4" to "km/h", splitUnit("12.4 km/h"))
        assertEquals("1 200" to "m", splitUnit("1 200\u00A0m"))
        assertEquals("–" to "", splitUnit("–"))
    }

    @Test
    fun theCircleLeavesTheLargeNumberItsWidth() {
        val small = PanelPlace(192f, 192f, 0.32f, isRound = true)
        // At the middle nearly the whole panel; at the top and the bottom less, yet a third of it.
        assertTrue(small.right - small.left(Slot.MAIN) > 0.27f * 192)
        listOf(Slot.TOP, Slot.LINE, Slot.SECOND_OF_TWO).forEach { slot ->
            assertTrue(slot.name, small.left(slot) > small.left(Slot.MAIN))
            assertTrue(slot.name, small.right - small.left(slot) > 0.11f * 192)
        }
    }

    @Test
    fun theSlotsFollowOneAnother() {
        val two = setOf(Slot.FIRST_OF_TWO, Slot.SECOND_OF_TWO)
        val slots = Slot.entries - Slot.TOP_WITHOUT_TURN
        (slots - two).zipWithNext { upper, lower -> assertTrue("$upper $lower", upper.bottom < lower.top) }
        val withTwo = slots - setOf(Slot.LINE_ICON, Slot.LINE)
        withTwo.zipWithNext { upper, lower -> assertTrue("$upper $lower", upper.bottom < lower.top) }
        assertTrue(Slot.TOP_WITHOUT_TURN.bottom < Slot.MAIN.top)
    }

    @Test
    fun aRectangularScreenLeavesEveryRowTheSame() {
        val square = PanelPlace(180f, 210f, 0.38f, isRound = false)
        assertEquals(1, Slot.entries.map { square.left(it) }.distinct().size)
    }
}
