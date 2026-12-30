package app.organicmaps.wear.ui

import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.layout.LayoutCoordinates
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Test
import org.mockito.Mockito.mock
import org.mockito.Mockito.`when`

/** The frames over the map the free area is cut from (wearable::screen::GetFreeArea, in navigation_screen_tests). */
class MapControlsTest {
    private val told = mutableListOf<FloatArray>()
    private val controls = MapControls { told += it }

    @Test
    fun eachControlIsToldAsItsFourSides() {
        controls.put("menu", Rect(10f, 20f, 40f, 50f))
        controls.put("bar", Rect(0f, 300f, 384f, 384f))
        assertArrayEquals(floatArrayOf(10f, 20f, 40f, 50f, 0f, 300f, 384f, 384f), told.last(), 0f)
    }

    @Test
    fun aControlLaidOutAgainInPlaceTellsNothing() {
        controls.put("menu", Rect(10f, 20f, 40f, 50f))
        controls.put("menu", Rect(10f, 20f, 40f, 50f))
        assertEquals(1, told.size)
        controls.put("menu", Rect(10f, 30f, 40f, 60f))
        assertArrayEquals(floatArrayOf(10f, 30f, 40f, 60f), told.last(), 0f)
    }

    @Test
    fun aControlGoneIsNoLongerCut() {
        controls.put("card", Rect(50f, 200f, 330f, 280f))
        controls.remove("card")
        assertEquals(0, told.last().size)
        // Gone already: nothing new.
        controls.remove("card")
        assertEquals(2, told.size)
    }

    @Test
    fun aMapCoveredByAScreenKeepsThem() {
        val map = mock(LayoutCoordinates::class.java)
        controls.map = map
        `when`(map.isAttached).thenReturn(true)
        controls.put("menu", Rect(0f, 0f, 10f, 10f))
        controls.put("cross", Rect(20f, 0f, 30f, 10f))
        controls.remove("cross")
        assertEquals(3, told.size)
        `when`(map.isAttached).thenReturn(false)
        controls.remove("menu")
        assertEquals(3, told.size)
    }
}
