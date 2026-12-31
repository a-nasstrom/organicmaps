package app.organicmaps.wear.route

import android.content.Context
import android.media.AudioAttributes
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.PowerManager
import android.os.SystemClock
import android.os.VibrationAttributes
import android.os.VibrationEffect
import android.os.Vibrator
import app.organicmaps.wear.core.NoticeNative
import app.organicmaps.wear.core.SessionNative

/**
 * The taps on the wrist by their meaning, instead of the phone's voice (Navigator.Tap in the watchOS app): a light one
 * before a turn, then the turn's side at it, told apart without looking: left is two pairs of taps, right one steady
 * row, as Apple's watch taps its own turns (our choice of the rhythm: Wear OS has no taps of the sides). A tap never
 * cuts off one as important or more ([delay], the core's rule): it comes right after it, the most important of those
 * that wait, the last one of these. Main thread.
 */
internal class TurnTaps(
    context: Context,
    private val delay: (asked: Int, playing: Int, secondsLeft: Double) -> Double = { asked, playing, secondsLeft ->
        NoticeNative.nativeTapDelay(asked, playing, secondsLeft)
    },
    private val isEnabled: () -> Boolean,
) {
    // wearable::screen::TapRank, in its order.
    private enum class Rank { TURN, ROUTE, OTHER }

    // Pauses and vibrations in turn, milliseconds, the first a pause.
    private class Tap(val rank: Rank, vararg val pattern: Long)

    private val vibrator = context.getSystemService(Vibrator::class.java)
    private val main = Handler(Looper.getMainLooper())

    // With the wrist down the watch sleeps between positions: awake until the tap that waits.
    private val awake =
        context
            .getSystemService(PowerManager::class.java)
            .newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "app.organicmaps.wear:taps")
            .apply { setReferenceCounted(false) }

    private var playing = Rank.OTHER
    private var playingUntil = 0L
    private var waiting: Tap? = null
    private val playWaiting =
        Runnable {
            waiting?.let {
                waiting = null
                vibrate(it)
            }
        }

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

            Notice.BACK_ON_ROUTE, Notice.ROUTE_START -> play(ON_ROUTE)
        }
    }

    /** At a stop or the finish; told also without the taps of the turns. */
    fun arrival() = vibrate(ARRIVAL)

    /** Something to look at that is not a turn. */
    fun attention() = play(ATTENTION)

    /** A workout stands or goes on; told, as the rest of it, also without the taps of the turns. */
    fun paused(isPaused: Boolean) = vibrate(if (isPaused) PAUSED else RESUMED)

    /** 3, 2, 1 before an outing, then its start ([SessionNative.Countdown]). */
    fun countdown(tap: Int) = when (tap) {
        SessionNative.Countdown.TAP_LIGHT -> vibrate(COUNT)
        SessionNative.Countdown.TAP_STRONG -> vibrate(START)
        else -> Unit
    }

    /** The map came under the mark that chooses a point: as light as a button's, left out while another tap plays. */
    fun picked() {
        if (now() < playingUntil) return
        vibrator?.vibrate(VibrationEffect.createPredefined(VibrationEffect.EFFECT_CLICK))
    }

    /** A lap done, the start again. */
    fun told() = vibrate(GOOD)

    private fun play(tap: Tap) {
        if (isEnabled()) vibrate(tap)
    }

    private fun vibrate(tap: Tap) {
        val seconds = delay(tap.rank.ordinal, playing.ordinal, (playingUntil - now()) / MS_PER_S)
        if (seconds > 0) {
            if (waiting.let { it == null || tap.rank <= it.rank }) waiting = tap
            val millis = (seconds * MS_PER_S).toLong()
            awake.acquire(millis + AWAKE_SPARE_MS)
            main.removeCallbacks(playWaiting)
            main.postDelayed(playWaiting, millis)
            return
        }
        playing = tap.rank
        playingUntil = now() + tap.pattern.sum()
        vibrator?.let { vibrateAsAlarm(it, VibrationEffect.createWaveform(tap.pattern, NO_REPEAT)) }
    }

    // Without a usage the system takes the short ones for an answer to a touch: silent with these turned off or while
    // the battery is saved. The user asked to be told and does not look at the watch.
    private fun vibrateAsAlarm(vibrator: Vibrator, effect: VibrationEffect) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            vibrator.vibrate(effect, VibrationAttributes.createForUsage(VibrationAttributes.USAGE_ALARM))
        } else {
            @Suppress("DEPRECATION")
            vibrator.vibrate(effect, AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_ALARM).build())
        }
    }

    private fun now() = SystemClock.elapsedRealtime()

    private companion object {
        const val NO_REPEAT = -1
        const val MS_PER_S = 1000.0
        const val AWAKE_SPARE_MS = 500L
        val APPROACHING = Tap(Rank.TURN, 0, 60)
        val LEFT = Tap(Rank.TURN, 0, 60, 80, 60, 260, 60, 80, 60)
        val RIGHT = Tap(Rank.TURN, 0, 60, 80, 60, 80, 60, 80, 60, 80, 60, 80, 60)
        val OTHER_TURN = Tap(Rank.TURN, 0, 250)
        val TURN_AROUND = Tap(Rank.TURN, 0, 250, 120, 250)
        val OFF_ROUTE = Tap(Rank.ROUTE, 0, 500)
        val ON_ROUTE = Tap(Rank.ROUTE, 0, 60, 80, 160)
        val ARRIVAL = Tap(Rank.ROUTE, 0, 60, 80, 60, 80, 400)
        val ATTENTION = Tap(Rank.OTHER, 0, 60)
        val GOOD = Tap(Rank.OTHER, 0, 60, 80, 160)
        val PAUSED = Tap(Rank.OTHER, 0, 300)
        val RESUMED = Tap(Rank.OTHER, 0, 80, 80, 80)
        val COUNT = Tap(Rank.OTHER, 0, 40)

        // Right before the first turn's.
        val START = Tap(Rank.TURN, 0, 400)
    }
}
