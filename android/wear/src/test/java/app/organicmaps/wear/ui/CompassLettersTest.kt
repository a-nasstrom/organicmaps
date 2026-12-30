package app.organicmaps.wear.ui

import android.app.Application
import android.graphics.Path
import android.graphics.RectF
import kotlin.math.hypot
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35], application = Application::class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
class CompassLettersTest {
    private fun bounds(path: Path) = RectF().also { path.computeBounds(it, true) }

    private fun letters(vararg names: String) = CompassLetters(names.asList(), HEIGHT).paths.map(::bounds)

    @Test
    fun lettersAreAroundTheMiddleAndTwoAreSmaller() {
        val (one, two) = letters("N", "NE")
        for (letter in listOf(one, two)) {
            assertEquals(0f, letter.centerX(), 0.01f)
            assertEquals(0f, letter.centerY(), 0.01f)
        }
        assertEquals(0.27f / 0.38f, two.height() / one.height(), 0.05f)
        // An accent of its own code is not a second letter.
        val (whole, composed) = letters("É", "E\u0301")
        assertEquals(whole.height(), composed.height(), 1f)
    }

    /** The widest comes no nearer to the needle's ends, and all of two letters are as much smaller. */
    @Test
    fun tooWideLettersAreSmaller() {
        val usual = letters("N", "II")
        val (one, narrow, wide) = letters("N", "II", "WWWW")
        assertEquals(usual[0], one)
        assertEquals(HEIGHT * 0.3f, hypot(wide.width() / 2, wide.height() / 2), 0.01f)
        assertTrue(narrow.height() < usual[1].height() * 0.9f)
    }

    private companion object {
        const val HEIGHT = 100f
    }
}
