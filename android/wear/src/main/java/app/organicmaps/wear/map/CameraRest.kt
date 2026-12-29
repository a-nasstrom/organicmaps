package app.organicmaps.wear.map

import android.os.Handler
import android.os.Looper

/**
 * Tells once the camera rests a moment, as AppModel does on watchOS. The map is drawn anew for each turn of the arrow
 * too, many times a second: only another place or zoom starts the wait again. Main thread.
 */
internal class CameraRest(private val onRest: () -> Unit) {
    private val main = Handler(Looper.getMainLooper())
    private val rest = Runnable { onRest() }
    private var camera: Triple<Double, Double, Double>? = null

    /** Where the map drawn now is. */
    fun setCamera(lat: Double, lon: Double, zoom: Double) {
        val new = Triple(lat, lon, zoom)
        if (new == camera) return
        camera = new
        restart()
    }

    /** The wait begins again where the camera is. */
    fun restart() {
        main.removeCallbacks(rest)
        main.postDelayed(rest, DELAY_MS)
    }

    internal companion object {
        const val DELAY_MS = 400L
    }
}
