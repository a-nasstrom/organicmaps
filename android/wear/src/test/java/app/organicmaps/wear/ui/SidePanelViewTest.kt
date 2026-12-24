package app.organicmaps.wear.ui

import app.organicmaps.wear.R
import app.organicmaps.wear.route.Metric
import kotlin.math.sqrt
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
    fun everyRowKeepsItsGaps() {
        (places(192f) + places(240f)).forEach { round ->
            val radius = round.width / 2
            Slot.entries.forEach { slot ->
                val span = round.span(slot)
                listOf(span.top, span.bottom).forEach { y ->
                    val fromMiddle = (y - 0.5f) * round.height
                    val rim = radius - sqrt(radius * radius - fromMiddle * fromMiddle)
                    assertTrue(slot.name, round.left(slot) - rim > 0.0299f * round.width)
                }
                // Room for three digits and a sign yet.
                assertTrue(slot.name, round.right - round.left(slot) > 0.115f * round.width)
            }
            assertEquals(0.03f * round.width, 0.32f * round.width - round.line - round.right, 0.01f)
            // The large number has nearly the whole panel.
            assertTrue(round.right - round.left(Slot.MAIN) > 0.235f * round.width)
        }
    }

    private fun places(side: Float) =
        listOf(true, false).map { PanelPlace(side, side, 0.32f, isRound = true, hasTurn = it) }

    // What a screen reader tells beside each number.
    @Test
    fun aRowIsNamedByItsMetric() {
        val speed = SidePanel.Field(Metric.AVERAGE_SPEED, 1.4)
        val left = SidePanel.Field(Metric.REMAINING_DISTANCE, 600.0)
        fun panel(isToStart: Boolean) = SidePanel(
            state = SidePanel.State.CURRENT,
            heartRate = null,
            heartZone = null,
            isPositionLostTold = false,
            turn = null,
            metersToRoute = null,
            main = left,
            lines = listOf(speed),
            isToStart = isToStart,
            progress = null,
            share = 0.3,
        )
        assertEquals(R.string.watch_distance_left, panel(isToStart = false).title(left))
        assertEquals(R.string.watch_to_start, panel(isToStart = true).title(left))
        assertEquals(R.string.watch_average_speed, panel(isToStart = true).title(speed))
    }

    @Test
    fun theSlotsFollowOneAnother() {
        val two = setOf(Slot.FIRST_OF_TWO, Slot.SECOND_OF_TWO)
        val ofTurn = setOf(Slot.ARROW, Slot.TURN_DISTANCE)
        listOf(true, false).forEach { hasTurn ->
            val slots = if (hasTurn) Slot.entries else Slot.entries - ofTurn
            listOf(slots - two, slots - Slot.LINE).forEach { rows ->
                rows.zipWithNext { upper, lower ->
                    assertTrue("$upper $lower", upper.span(hasTurn).bottom < lower.span(hasTurn).top)
                }
            }
        }
    }

    // Without a turn, where the circle leaves the panel its whole width.
    @Test
    fun theLargeNumberIsInTheMiddle() {
        val main = Slot.MAIN.span(hasTurn = false)
        assertEquals(0.5f, (main.top + main.bottom) / 2, 0.001f)
    }

    @Test
    fun aRectangularScreenLeavesEveryRowTheSame() {
        val square = PanelPlace(180f, 210f, 0.38f, isRound = false, hasTurn = true)
        assertEquals(1, Slot.entries.map { square.left(it) }.distinct().size)
        assertEquals(0.03f * square.width, square.left(Slot.MAIN), 0.01f)
        assertEquals(0.03f * square.width, square.share * square.width - square.line - square.right, 0.01f)
    }
}
