package app.organicmaps.wear.ui

import org.junit.Assert.assertEquals
import org.junit.Test

class MapCoverTest {
    @Test
    fun toldOnceForAllDialogs() {
        val told = mutableListOf<Boolean>()
        val cover = MapCover(told::add)
        cover.add()
        cover.add()
        cover.remove()
        assertEquals("One dialog is still there", listOf(true), told)
        cover.remove()
        assertEquals(listOf(true, false), told)
        cover.add()
        assertEquals("The next dialog", listOf(true, false, true), told)
    }
}
