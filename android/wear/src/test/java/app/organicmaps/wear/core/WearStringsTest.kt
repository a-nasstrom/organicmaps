package app.organicmaps.wear.core

import org.junit.Assert.assertEquals
import org.junit.Test

class WearStringsTest {
    // The Persian decimal separator is two bytes in the core: cut to one, it crashed the app with any "6٫3".
    @Test
    fun theSeparatorsAreApart() {
        assertEquals(".\n,", WearStrings.numberSeparators("en"))
        assertEquals(",\n\u00A0", WearStrings.numberSeparators("ru"))
        assertEquals("\u066B\n\u066C", WearStrings.numberSeparators("fa"))
    }
}
