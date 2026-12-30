package app.organicmaps.wear.ui

import app.organicmaps.wear.R
import app.organicmaps.wear.route.LoopClimb
import app.organicmaps.wear.route.LoopEnds
import app.organicmaps.wear.route.LoopSettings
import app.organicmaps.wear.route.LoopSurface
import app.organicmaps.wear.route.Navigator
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class LoopWishesTest {
    @Test
    fun theListsOfTheWishes() {
        assertEquals(
            listOf(
                R.string.watch_loop_surface_any,
                R.string.watch_loop_surface_trails,
                R.string.watch_loop_surface_paved,
            ),
            LoopWish.SURFACE.choices.map { it.title },
        )
        assertEquals(
            listOf(R.string.watch_loop_climb_any, R.string.watch_loop_climb_flatter, R.string.watch_loop_climb_hilly),
            LoopWish.CLIMB.choices.map { it.title },
        )
        // Any, the eight sides from the north and a point.
        assertEquals(
            listOf(R.string.watch_direction_any) + DIRECTIONS + R.string.watch_loop_towards,
            LoopWish.DIRECTION.choices.map { it.title },
        )
        for (wish in LoopWish.entries) assertEquals(listOf(true), wish.choices.map { it.isAny }.filter { it })
        assertEquals(315f, LoopWish.DIRECTION.choices[8].degrees)
    }

    /** What is chosen is the one kept. */
    @Test
    fun aChoiceIsTheOneChosen() {
        for (wish in LoopWish.entries) {
            for (choice in wish.choices - LoopChoice.Towards) {
                assertEquals(choice, wish.chosen(LoopSettings().with(choice), LoopEnds()))
            }
        }
        val asked = LoopSettings(climb = LoopClimb.HILLY, surface = LoopSurface.TRAILS, side = 3)
        assertEquals(asked.copy(side = -1), asked.with(LoopChoice.Side(-1)))
    }

    @Test
    fun aPointComesBeforeTheSide() {
        val ends = LoopEnds(towards = Navigator.Point("Lake", 46.6, 14.2))
        assertEquals(LoopChoice.Towards, LoopWish.DIRECTION.chosen(LoopSettings(side = 3), ends))
        assertTrue(LoopWish.SURFACE.chosen(LoopSettings(), ends).isAny)
    }
}
