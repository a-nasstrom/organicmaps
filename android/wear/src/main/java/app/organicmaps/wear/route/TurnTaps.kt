package app.organicmaps.wear.route

import android.content.Context
import android.os.VibrationEffect
import android.os.Vibrator
import app.organicmaps.wear.core.SessionNative

/**
 * The taps on the wrist by their meaning, instead of the phone's voice (Navigator.Tap in the watchOS app): a light one
 * before a turn, then the turn's side at it, told apart without looking: left is two pairs of taps, right one steady
 * row, as Apple's watch taps its own turns (our choice of the rhythm: Wear OS has no taps of the sides).
 */
internal class TurnTaps(context: Context, private val isEnabled: () -> Boolean) {
    private val vibrator = context.getSystemService(Vibrator::class.java)

    fun play(notice: Notice, turn: Turn) {
        when (notice) {
            Notice.NONE -> Unit

            Notice.APPROACHING -> play(APPROACHING)

            Notice.TURN ->
                play(
                    when (turn.side) {
                        Turn.Side.LEFT -> LEFT
                        Turn.Side.RIGHT -> RIGHT
                        Turn.Side.NONE -> OTHER_TURN
                    },
                )

            Notice.TURN_AROUND -> play(TURN_AROUND)

            Notice.OFF_ROUTE -> play(OFF_ROUTE)

            Notice.BACK_ON_ROUTE, Notice.ROUTE_START -> play(GOOD)
        }
    }

    fun arrival() = play(ARRIVAL)

    /** Something to look at that is not a turn. */
    fun attention() = play(APPROACHING)

    /** A workout stands or goes on; told, as the rest of it, also without the taps of the turns. */
    fun paused(isPaused: Boolean) = vibrate(if (isPaused) PAUSED else RESUMED)

    /** 3, 2, 1 before an outing, then its start ([SessionNative.Countdown]). */
    fun countdown(tap: Int) = when (tap) {
        SessionNative.Countdown.TAP_LIGHT -> vibrate(COUNT)
        SessionNative.Countdown.TAP_STRONG -> vibrate(START)
        else -> Unit
    }

    /** The map came under the mark that chooses a point: as light as a button's. */
    fun picked() {
        vibrator?.vibrate(VibrationEffect.createPredefined(VibrationEffect.EFFECT_CLICK))
    }

    /** A lap done, the start again. */
    fun told() = vibrate(GOOD)

    private fun play(pattern: LongArray) {
        if (isEnabled()) vibrate(pattern)
    }

    private fun vibrate(pattern: LongArray) {
        vibrator?.vibrate(VibrationEffect.createWaveform(pattern, NO_REPEAT))
    }

    // Pauses and vibrations in turn, milliseconds, the first a pause.
    private companion object {
        const val NO_REPEAT = -1
        val APPROACHING = longArrayOf(0, 60)
        val LEFT = longArrayOf(0, 60, 80, 60, 260, 60, 80, 60)
        val RIGHT = longArrayOf(0, 60, 80, 60, 80, 60, 80, 60, 80, 60, 80, 60)
        val OTHER_TURN = longArrayOf(0, 250)
        val TURN_AROUND = longArrayOf(0, 250, 120, 250)
        val OFF_ROUTE = longArrayOf(0, 500)
        val GOOD = longArrayOf(0, 60, 80, 160)
        val PAUSED = longArrayOf(0, 300)
        val RESUMED = longArrayOf(0, 80, 80, 80)
        val COUNT = longArrayOf(0, 40)
        val START = longArrayOf(0, 400)
        val ARRIVAL = longArrayOf(0, 60, 80, 60, 80, 400)
    }
}
