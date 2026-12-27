package app.organicmaps.wear.ui

import kotlin.math.ceil
import org.junit.Assert.assertEquals
import org.junit.Test

class NoticePlateTest {
    // Each letter is 10 pixels wide in the usual size; lines break at spaces.
    private val words =
        NoticeRoom.Words { text, scale, maxWidth, lines ->
            val letter = 10 * scale
            val rows = mutableListOf("")
            for (word in text.split(' ')) {
                val longer = "${rows.last()} $word".trim()
                if (longer.length * letter <= maxWidth) rows[rows.lastIndex] = longer else rows += word
            }
            val width = ceil(rows.maxOf { it.length } * letter).toInt()
            width.takeIf { rows.size == lines && it <= maxWidth }
        }

    private fun form(width: Int, vararg texts: String, number: Int = 0, sign: Int = 15, isOneLine: Boolean = false) =
        NoticeRoom(width, sign, number, gap = 5, lowMargin = 10, margin = 8).form(texts.toList(), isOneLine, words)

    @Test
    fun shortWordsAreALineOfTheirOwnWidth() {
        assertEquals(NoticeForm("At goal", 1f, width = 70), form(200, "At goal"))
    }

    @Test
    fun twoFullLinesComeBeforeASmallerOne() {
        assertEquals(NoticeForm("Drinking water", 1f, width = 80, lines = 2), form(120, "Drinking water"))
    }

    @Test
    fun oneWordGetsSmallerRatherThanBroken() {
        assertEquals(NoticeForm("Turnaround", 0.9f, width = 90), form(130, "Turnaround"))
    }

    @Test
    fun signAndNumberGoOverTheWordsWhereARowIsTooNarrow() {
        val over = NoticeForm("Off the way", 1f, width = 110, isSignOver = true)
        assertEquals(over, form(126, "Off the way", number = 60))
    }

    @Test
    fun shorterTextIsTakenBeforeTheSignIsLeft() {
        assertEquals(NoticeForm("Late", 1f, width = 40), form(80, "Arrival after the sunset", "Late"))
        val alone = NoticeForm("Recalculating route", 0.75f, width = 98, lines = 2, hasSign = false)
        assertEquals(alone, form(118, "Recalculating route", sign = 25))
    }

    @Test
    fun overTheCardsTheLineShrinksWithItsNumberThenRuns() {
        assertEquals(NoticeForm("Off route", 0.8f, width = 72), form(162, "Off route", number = 55, isOneLine = true))
        assertEquals(NoticeForm("Off route", 1f, width = null), form(120, "Off route", number = 60, isOneLine = true))
    }

    @Test
    fun wordsRunOnlyWhenNothingFits() {
        assertEquals(NoticeForm("Unbreakable", 1f, width = null), form(60, "Unbreakable"))
        assertEquals(
            NoticeForm("Unbreakable", 1f, width = null, isSignOver = true),
            form(60, "Unbreakable", number = 20),
        )
    }
}
