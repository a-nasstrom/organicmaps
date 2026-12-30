package app.organicmaps.wear.map

import app.organicmaps.wear.core.OtherWaysNative

/** The other ways of the planned route on the map, with their labels clear of the controls over it. Main thread. */
internal class OtherWaysOnMap(private val renderer: MapRenderer) {
    private var isShown = false
    private var controls = FloatArray(0)
    private var screen = FloatArray(0)

    /** As the core told them (OtherWaysNative.nativeFound), a label for each; without labels none. */
    fun set(ways: ByteArray, labels: List<String>) {
        isShown = labels.isNotEmpty()
        renderer.changeMap { map -> OtherWaysNative.nativeSetOnMap(map, ways, labels.toTypedArray()) }
        keepClear()
    }

    /** As MapFit has them; the system's clock is over the map too. */
    fun controlsChanged(controls: FloatArray, screen: FloatArray) {
        val widthPx = screen[0]
        val pxPerDp = screen[3]
        this.controls = controls + floatArrayOf(0f, 0f, widthPx, CLOCK_HEIGHT_DP * pxPerDp)
        this.screen = screen
        keepClear()
    }

    private fun keepClear() {
        if (!isShown || screen.isEmpty()) return
        val controls = controls
        val screen = screen
        renderer.changeMap { map -> OtherWaysNative.nativeSetControls(map, controls, screen) }
    }

    /** The number of the one a tap at a point of the map means, as MapRenderer.pick; null for none. */
    fun at(point: Pair<Double, Double>, radiusPx: Float, zoom: Double, onResult: (Int?) -> Unit) {
        if (!isShown) return onResult(null)
        renderer.askFrame(point, zoom, onResult) { map, (x, y), scale ->
            OtherWaysNative.nativeAt(map, x, y, radiusPx * scale).takeIf { it >= 0 }
        }
    }
}
