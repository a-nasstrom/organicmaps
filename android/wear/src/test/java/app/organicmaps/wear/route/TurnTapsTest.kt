package app.organicmaps.wear.route

import android.content.Context
import android.os.Looper
import android.os.Vibrator
import androidx.test.core.app.ApplicationProvider
import java.time.Duration
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class TurnTapsTest {
    private val context = ApplicationProvider.getApplicationContext<Context>()
    private val vibrator = shadowOf(context.getSystemService(Vibrator::class.java))
    private var isEnabled = true

    // As the core's rule (navigation_screen_tests.cpp), with its pause of 0.3 s.
    private val taps =
        TurnTaps(context, { asked, playing, left -> if (left <= 0 || asked < playing) 0.0 else left + GAP }) {
            isEnabled
        }

    @Test
    fun aTurnsTapIsNotCutOffByALessImportantOne() {
        taps.play(Notice.TURN, Turn.LEFT)
        taps.told()
        assertArrayEquals(LEFT, vibrator.pattern)
        pass(LEFT.sum() + 299)
        assertArrayEquals(LEFT, vibrator.pattern)
        pass(1)
        assertArrayEquals(LAP, vibrator.pattern)
    }

    @Test
    fun ofThoseThatWaitTheMostImportantComes() {
        taps.play(Notice.TURN, Turn.LEFT)
        taps.told()
        taps.arrival()
        taps.paused(true)
        pass(2000)
        assertArrayEquals(ARRIVAL, vibrator.pattern)
        // The others have their cards: nothing more comes.
        pass(5000)
        assertArrayEquals(ARRIVAL, vibrator.pattern)
    }

    @Test
    fun aTurnsTapComesAtOnceOverALap() {
        taps.told()
        taps.play(Notice.TURN, Turn.LEFT)
        assertArrayEquals(LEFT, vibrator.pattern)
    }

    @Test
    fun aTapThatWaitsIsNotLostToATurnMeanwhile() {
        taps.arrival()
        taps.play(Notice.OFF_ROUTE, Turn.NONE)
        taps.play(Notice.TURN, Turn.LEFT)
        assertArrayEquals(LEFT, vibrator.pattern)
        pass(ARRIVAL.sum() + 300)
        assertArrayEquals(longArrayOf(0, 500), vibrator.pattern)
    }

    /** The setting is of the turns: a stop, the arrival, a lap are told without them. */
    @Test
    fun withoutTheTapsOfTheTurnsTheArrivalIsTold() {
        isEnabled = false
        taps.play(Notice.TURN, Turn.LEFT)
        taps.play(Notice.OFF_ROUTE, Turn.NONE)
        taps.attention()
        assertFalse(vibrator.isVibrating)
        taps.arrival()
        assertTrue(vibrator.isVibrating)
        assertArrayEquals(ARRIVAL, vibrator.pattern)
        assertEquals(-1, vibrator.repeat)
    }

    private fun pass(millis: Long) {
        shadowOf(Looper.getMainLooper()).idleFor(Duration.ofMillis(millis))
    }

    private companion object {
        const val GAP = 0.3
        val LEFT = longArrayOf(0, 60, 80, 60, 260, 60, 80, 60)
        val LAP = longArrayOf(0, 60, 80, 160)
        val ARRIVAL = longArrayOf(0, 60, 80, 60, 80, 400)
    }
}
