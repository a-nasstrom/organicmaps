package app.organicmaps.wear.ui

import org.junit.Assert.assertEquals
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
    fun rowsAroundTheMiddleWhereAllFit() {
        val rows = listOf(PlacedRow(10, true, 90f), PlacedRow(20, true, 90f), PlacedRow(6, false, 90f))
        // 10 + the largest gap + 20 + the inner gap + 6 = 52 of 200.
        assertEquals(listOf(74, 96, 120), placeRows(rows, 200, 4..12, 4))
    }

    @Test
    fun aWideRowIsMovedToTheMiddle() {
        // The number under a tall turn may not be lower than 25 from the middle: all go up.
        val rows = listOf(PlacedRow(10, true, 90f), PlacedRow(50, true, 100f), PlacedRow(20, true, 25f))
        assertEquals(listOf(21, 43, 105), placeRows(rows, 200, 4..12, 4))
        // The heart over it not higher than 70: the gaps give way first.
        val held = listOf(PlacedRow(10, true, 70f), PlacedRow(50, true, 100f), PlacedRow(20, true, 25f))
        assertEquals(listOf(31, 48, 105), placeRows(held, 200, 4..12, 4))
    }

    @Test
    fun whatDoesNotFitIsOverAlikeAtBothEnds() {
        val rows = listOf(PlacedRow(10, true, 51f), PlacedRow(50, true, 100f), PlacedRow(20, true, 25f))
        val tops = placeRows(rows, 200, 4..12, 4)
        assertEquals(listOf(4, 4), listOf(tops[1] - tops[0] - 10, tops[2] - tops[1] - 50))
        assertEquals(49 - tops[0], tops[2] + 20 - 125)
    }
}
