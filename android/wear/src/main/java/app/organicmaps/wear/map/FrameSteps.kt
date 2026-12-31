package app.organicmaps.wear.map

import android.os.SystemClock
import android.view.Choreographer
import kotlin.math.ceil

/**
 * What glides, at the screen's rate while it goes on: [step] with the uptime and the seconds since the last one tells
 * whether it does, then [onStep] draws it and tells the seconds without a step beyond the next frame, while nothing it
 * moves would be seen. After such a pause [onPassed] makes up for its steps, between these seconds ago.
 */
internal class FrameSteps(
    private val step: (now: Long, seconds: Double) -> Boolean,
    private val onStep: () -> Double,
    private val onPassed: (from: Double, to: Double) -> Unit,
) {
    private val choreographer = Choreographer.getInstance()
    private val next = Choreographer.FrameCallback { next() }
    private var last = 0L
    private var isPaused = false

    var isRunning = false
        private set

    /** All stops where it is while so, and goes on after it. */
    var isWaiting = false
        set(value) {
            if (field == value) return
            field = value
            if (value) stop() else start()
        }

    fun start() {
        if (isWaiting) return
        // Something else to glide to, asked by hand too: from now on.
        if (isRunning && !isPaused) return
        isRunning = true
        goOn()
    }

    fun stop() {
        isRunning = false
        isPaused = false
        choreographer.removeFrameCallback(next)
    }

    /** Before the compass or the GPS tells something new, or anything is drawn: the glide goes on from here at once. */
    fun endPause() {
        if (!isPaused) return
        onPassed((SystemClock.uptimeMillis() - last) / MS_PER_S, 0.0)
        goOn()
    }

    private fun goOn() {
        isPaused = false
        last = SystemClock.uptimeMillis()
        choreographer.removeFrameCallback(next)
        choreographer.postFrameCallback(next)
    }

    private fun next() {
        val now = SystemClock.uptimeMillis()
        var seconds = (now - last) / MS_PER_S
        if (isPaused && seconds > FRAME_S) {
            onPassed(seconds, FRAME_S)
            seconds = FRAME_S
        }
        isPaused = false
        last = now
        isRunning = step(now, seconds)
        if (isRunning) choreographer.postFrameCallback(next)
        val pause = onStep()
        if (!isRunning || pause <= 0) return
        isPaused = true
        choreographer.removeFrameCallback(next)
        choreographer.postFrameCallbackDelayed(next, ceil(pause * MS_PER_S).toLong())
    }

    private companion object {
        const val MS_PER_S = 1000.0
        const val FRAME_S = 1.0 / 60
    }
}
