package app.organicmaps.wear.ui

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotEquals
import org.junit.Test

class MarqueeRunTest {
    @Test
    fun countingOnIsNoOtherText() {
        assertEquals(wordsOf("Tourist Info • 950 m"), wordsOf("Tourist Info • 1 040 m"))
        assertEquals(wordsOf("9 %"), wordsOf("10 %"))
        assertEquals(wordsOf("↗ 1,2 км"), wordsOf("↗ 12 км"))
    }

    @Test
    fun otherWordsAreAnotherText() {
        assertNotEquals(wordsOf("950 m"), wordsOf("1.2 km"))
        assertNotEquals(wordsOf("Караван-сарай"), wordsOf("Кафе"))
        assertNotEquals(wordsOf("東京駅"), wordsOf("京都駅"))
    }
}
