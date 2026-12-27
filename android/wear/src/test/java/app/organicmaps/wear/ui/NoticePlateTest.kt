package app.organicmaps.wear.ui

import kotlin.math.ceil
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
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
    fun slightlySmallerLineComesBeforeTwoFullOnes() {
        // The room of the words in one line: 126 of their 140, then a pixel less.
        assertEquals(NoticeForm("Drinking water", 0.9f, width = 126), form(166, "Drinking water"))
        assertEquals(NoticeForm("Drinking water", 1f, width = 80, lines = 2), form(165, "Drinking water"))
    }

    @Test
    fun longTextInTwoLinesComesBeforeTheShorterInOne() {
        val whole = NoticeForm("Arrival after sunset", 1f, width = 130, lines = 2)
        assertEquals(whole, form(170, "Arrival after sunset", "Late"))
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

    // In a row its words would fit only smaller, in two lines.
    @Test
    fun largeWordsUnderTheNumberComeBeforeSmallerOnesInARow() {
        val over = NoticeForm("Off the way", 1f, width = 110, isSignOver = true)
        assertEquals(over, form(142, "Off the way", number = 60))
    }

    @Test
    fun wordsAloneComeBeforeSmallerOnesWithTheirSign() {
        val line = NoticeForm("Turnaround", 0.95f, width = 95, hasSign = false)
        assertEquals(line, form(115, "Turnaround"))
        val two = NoticeForm("Recalculating route", 0.9f, width = 117, lines = 2, hasSign = false)
        assertEquals(two, form(133, "Recalculating route", sign = 25))
    }

    // Where nothing is large enough the same order goes on, size by size.
    @Test
    fun smallerWordsKeepTheOrder() {
        assertEquals(NoticeForm("Turnaround", 0.8f, width = 80, hasSign = false), form(100, "Turnaround"))
        val over = NoticeForm("Off the way", 0.8f, width = 88, isSignOver = true)
        assertEquals(over, form(105, "Off the way", number = 60))
    }

    @Test
    fun withoutANumberTheSignIsNeverOverTheWords() {
        for (width in 40..220) {
            for (text in listOf("Turnaround", "Recalculating route", "Arrival after sunset")) {
                assertFalse("$width $text", form(width, text).isSignOver)
            }
        }
    }

    @Test
    fun shorterTextIsTakenWhereTheLongOneDoesNotFit() {
        assertEquals(NoticeForm("Late", 1f, width = 40), form(80, "Arrival after the sunset", "Late"))
        // Two smaller lines of the long one are still before it.
        val whole = NoticeForm("Arrival after sunset", 0.8f, width = 96, lines = 2)
        assertEquals(whole, form(114, "Arrival after sunset", "Late", sign = 0))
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
