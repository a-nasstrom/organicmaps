package app.organicmaps.wear.ui

import org.junit.Assert.assertEquals
import org.junit.Test

/** What the bin behind a row does (docs/WEARABLES_FEATURES.md, "Deleting, the same on both watches"). */
class RowBinTest {
    private val done = mutableListOf<String>()

    @Test
    fun whatIsSavedIsAskedAboutEitherWay() {
        val bin = RowBin.ofSaved { done += "asked" }
        bin.onPress()
        bin.onFullSwipe()
        assertEquals(listOf("asked", "asked"), done)
    }

    @Test
    fun aFullSwipeOfAPointOnlyOpensIt() {
        val bin = RowBin.ofPlanned({ done += "removed" }) { done += "opened" }
        bin.onFullSwipe()
        assertEquals(listOf("opened"), done)
        bin.onPress()
        assertEquals(listOf("opened", "removed"), done)
    }
}
