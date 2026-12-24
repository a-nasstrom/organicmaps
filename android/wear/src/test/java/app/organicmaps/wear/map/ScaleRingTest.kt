package app.organicmaps.wear.map

import org.junit.Assert.assertEquals
import org.junit.Test

/** The room for the ring of scale: twice the way from its center to the nearest edge of what is seen of the map. */
class ScaleRingTest {
    private val size = MapSize(384, 384, tileSizePx = 512)

    @Test
    fun wholeScreenAroundItsMiddle() {
        assertEquals(384.0, seenAround(192f, 192f, scene(isRound = true), size), EPS)
        assertEquals(384.0, seenAround(192f, 192f, scene(isRound = false), size), EPS)
    }

    @Test
    fun upToThePanel() {
        // The panel takes 120 pixels at the left, the position is in the middle of the rest.
        val scene = scene(isRound = true, offsetX = 60f, freeWidth = 264f)
        assertEquals(264.0, seenAround(252f, 192f, scene, size), EPS)
    }

    @Test
    fun panelIsNoEdgeForAMovedMap() {
        // The user moved the map: the ring is around the screen's middle.
        assertEquals(384.0, seenAround(192f, 192f, scene(isRound = true, freeWidth = 264f), size), EPS)
    }

    @Test
    fun upToTheEdgeBelowALowPosition() {
        // 60 to the right and 80 below the middle: 100 from it, so 92 to the round edge.
        val round = scene(isRound = true, offsetX = 60f, freeWidth = 264f)
        assertEquals(184.0, seenAround(252f, 272f, round, size), EPS)
        val square = scene(isRound = false, offsetX = 60f, freeWidth = 264f)
        assertEquals(224.0, seenAround(252f, 272f, square, size), EPS)
    }

    private fun scene(isRound: Boolean, offsetX: Float = 0f, freeWidth: Float = 384f) = MapScene(
        MapCamera(46.6, 14.3, 16.0, centerOffsetXPx = offsetX),
        freeWidthPx = freeWidth,
        isRoundScreen = isRound,
    )

    private companion object {
        const val EPS = 1e-3
    }
}
