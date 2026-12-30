package app.organicmaps.wear.map

import android.os.SystemClock
import android.view.Choreographer

/**
 * What glides, at the screen's rate while it goes on: [step] with the uptime and the seconds since the last one tells
 * whether it does, then [onStep] draws it.
 */
internal class FrameSteps(private val step: (now: Long, seconds: Double) -> Boolean, private val onStep: () -> Unit) {
    private val choreographer = Choreographer.getInstance()
    private val next = Choreographer.FrameCallback { next() }
    private var last = 0L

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
        if (isRunning || isWaiting) return
        isRunning = true
        last = SystemClock.uptimeMillis()
        choreographer.postFrameCallback(next)
    }

    fun stop() {
        isRunning = false
        choreographer.removeFrameCallback(next)
    }

    private fun next() {
        val now = SystemClock.uptimeMillis()
        val seconds = (now - last) / MS_PER_S
        last = now
        isRunning = step(now, seconds)
        if (isRunning) choreographer.postFrameCallback(next)
        onStep()
    }

    private companion object {
        const val MS_PER_S = 1000.0
    }
}
