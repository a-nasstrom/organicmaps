package app.organicmaps.wear.map

import android.os.SystemClock
import app.organicmaps.wear.core.WearMapNative

/**
 * What the map shows whole and the selected point, kept clear of the controls over it (wearable::screen), as MapModel
 * does on watchOS: a route with its start, stops and finish clear, anything else all within the free area; fitted again
 * when the controls change right after it is shown, never later; a fit asked for before the map is laid out, or while
 * another screen covers it, waits for it.
 */
internal class MapFit(val host: Host) {
    /** The camera the fit reads and moves. */
    interface Host {
        val tileSizePx: Int
        val widthPx: Int
        val heightPx: Int

        val tiltRule: TiltRule

        fun camera(): MapCamera

        /** The camera where the slide going on ends, the one now without a slide. */
        fun cameraToBe(): MapCamera

        fun place(lat: Double, lon: Double, zoom: Double)

        fun slideTo(lat: Double, lon: Double)

        /** The zoom button's place changed ([zoomDial]). */
        fun zoomDialMoved()

        /** What lies over the map, the zoom button too, and the screen, both as the core takes them. */
        fun controlsChanged(controls: FloatArray, screen: FloatArray)
    }

    // The controls but the zoom button, which comes among them (wearable::screen::GetZoomDial).
    private var controls = FloatArray(0)
    private var zoomRequest: FloatArray? = null

    /**
     * The zoom button, its + and its -: the middles of each target and of what is drawn in it, x and y in pixels; null
     * while they are off or find no room.
     */
    var zoomDial: FloatArray? = null
        private set

    /** The + and the - are shown too. */
    var isZoomDialOpen = false
        set(value) {
            if (field == value) return
            field = value
            updateFreeArea()
        }

    /** Where the position is on the screen while the map follows it beside a panel, in pixels; null without a panel. */
    var ownPlace: FloatArray? = null
        set(value) {
            if (field contentEquals value) return
            field = value
            updateFreeArea()
        }

    // The controls with the zoom button: what the marks keep clear of.
    var allControls = FloatArray(0)
        private set
    private var freeArea = FloatArray(FREE_AREA_SIZE)
    private var pxPerDp = 1f
    private var isRoundScreen = true

    // The area last shown whole (south, west, north, east) until the map is moved or zoomed: shown again when the
    // controls change right after, never later.
    private var fitted: DoubleArray? = null
    private var fittedMarks = DoubleArray(0)
    private var fittedAt = 0L
    private var fitShownAt = 0L
    private var isFitPending = false
    private var hasControls = false
    private var focus: Pair<Double, Double>? = null
    private var isFocusLeast = false
    private var focusAt = 0L

    /** The area of the latitude and longitude pairs, the [marks] (such pairs too) clear; none for all. */
    fun show(latLons: FloatArray, marks: DoubleArray) {
        var south = Double.MAX_VALUE
        var north = -Double.MAX_VALUE
        var west = Double.MAX_VALUE
        var east = -Double.MAX_VALUE
        for (i in latLons.indices step 2) {
            south = minOf(south, latLons[i].toDouble())
            north = maxOf(north, latLons[i].toDouble())
            west = minOf(west, latLons[i + 1].toDouble())
            east = maxOf(east, latLons[i + 1].toDouble())
        }
        fitted = doubleArrayOf(south, west, north, east)
        fittedAt = SystemClock.uptimeMillis()
        fitShownAt = fittedAt
        focus = null
        fittedMarks = marks
        isFitPending = true
        fit()
    }

    /** An area is shown whole, or waits to be: the first position does not take the map from it. */
    val isShowing: Boolean get() = fitted != null

    // It goes on after the controls.
    private val mayFitAgain: Boolean get() = fitted != null && (isFitPending || followsControls(fittedAt, fitShownAt))

    /** The user moved the camera: what was shown stays as it is now. */
    fun dropAll() {
        fitted = null
        isFitPending = false
        focus = null
    }

    /** The camera went elsewhere for the app: no area to fit again. */
    fun dropFit() {
        fitted = null
    }

    /** The map's size changed, or its tiles came: the free area anew, a waiting fit made. */
    fun layoutChanged(isSizeChanged: Boolean) {
        if (isSizeChanged) updateFreeArea()
        if (isFitPending) fit()
    }

    /**
     * Before the map has its size and tiles and the controls have been laid out, the fit waits and is made once they
     * are (review 6 P1-9); the second within which the controls fit it again starts then.
     */
    private fun fit() {
        val area = fitted ?: return
        val tileSize = host.tileSizePx
        if (tileSize == 0 || host.widthPx == 0 || !hasControls) return
        if (isFitPending) {
            isFitPending = false
            fittedAt = SystemClock.uptimeMillis()
            fitShownAt = fittedAt
        }
        val tilt = host.tiltRule
        val camera =
            WearMapNative.nativeFitOnScreen(
                area,
                fittedMarks,
                allControls,
                freeArea,
                screen(tileSize),
                tilt.isOuting,
                tilt.isBicycle,
                tilt.setting,
            )
        host.place(camera[0], camera[1], camera[2].coerceIn(MapCamera.MIN_ZOOM, MapCamera.MAX_ZOOM))
    }

    /**
     * The frames of what lies over the map, as Compose lays them out: fours of left, top, right, bottom in pixels. What
     * must stay seen keeps clear of them (wearable::screen::Screen).
     */
    fun setControls(frames: FloatArray, pxPerDp: Float, isRound: Boolean) {
        val isFirst = !hasControls
        hasControls = true
        val isSame = frames.contentEquals(controls) && pxPerDp == this.pxPerDp && isRound == isRoundScreen
        if (!isFirst && isSame) return
        controls = frames
        this.pxPerDp = pxPerDp
        isRoundScreen = isRound
        updateFreeArea()
        controlsChanged()
    }

    /**
     * Another screen covers the map, its controls gone: those it comes back with may be others. What is to be shown
     * whole meanwhile, or was right before, waits for them; anything else stays as the user left it.
     */
    fun controlsGone() {
        if (mayFitAgain) isFitPending = true
        hasControls = false
    }

    /**
     * The zoom button on: the middle of the target of "my position", x and y, then what a target and what is drawn in
     * it are wide, all in pixels; or off (null).
     */
    fun setZoomDial(request: FloatArray?) {
        if (request contentEquals zoomRequest) return
        zoomRequest = request
        updateFreeArea()
        if (hasControls) controlsChanged()
    }

    private fun controlsChanged() {
        // Only right after the view was shown (wearable::screen::FollowsControls): later the map stays where it is. A
        // layout still going on gets its time: the second starts again, up to 3 s after it was shown.
        if (fitted != null && isFitPending) {
            fit()
        } else if (mayFitAgain) {
            fittedAt = SystemClock.uptimeMillis()
            fit()
        } else if (focus != null && followsControls(focusAt, focusAt)) {
            keepFocusClear()
        }
    }

    /**
     * A panel comes over the [share] of the width at the left: what was in the middle goes aside with it. An area just
     * shown is fitted anew beside it.
     */
    fun makeWay(share: Double) {
        if (share <= 0 || mayFitAgain) return
        val tileSize = host.tileSizePx
        if (host.widthPx == 0 || tileSize == 0) return
        val x = (host.widthPx * (1 - share) / 2).toFloat()
        val (lat, lon) = host.camera().fromScreen(x, host.heightPx / 2f, host.widthPx, host.heightPx, tileSize)
        host.slideTo(lat, lon)
    }

    /**
     * The selected place or the pin, until the user moves the map: clear of the controls that come with it; with
     * [movesLeast] the map goes no farther than it needs.
     */
    fun setFocus(point: Pair<Double, Double>?, movesLeast: Boolean = false) {
        focus = point
        isFocusLeast = movesLeast
        focusAt = SystemClock.uptimeMillis()
        if (point != null) fitted = null
        keepFocusClear()
    }

    // The screen for the core: width, height, round (1) or not, pixels per dp, the tiles' size.
    private fun screen(tileSize: Int = 0) = floatArrayOf(
        host.widthPx.toFloat(),
        host.heightPx.toFloat(),
        if (isRoundScreen) 1f else 0f,
        pxPerDp,
        tileSize.toFloat(),
    )

    // The search of the free area is long: done when the controls or the screen change, not at each fit.
    private fun updateFreeArea() {
        val request = zoomRequest
        val dial =
            if (request == null || host.widthPx == 0) {
                null
            } else {
                WearMapNative.nativeZoomDial(controls, screen(), request, ownPlace)
            }
        allControls = controls
        if (request != null && dial != null) {
            val reach = request.last() / 2
            // The button alone, or all three.
            val shown = if (isZoomDialOpen) dial.size else ZOOM_PLACE_SIZE
            for (at in 0 until shown step ZOOM_PLACE_SIZE) {
                val x = dial[at + 2]
                val y = dial[at + 3]
                allControls += floatArrayOf(x - reach, y - reach, x + reach, y + reach)
            }
        }
        if (host.widthPx > 0) {
            freeArea = WearMapNative.nativeFreeArea(allControls, screen())
            host.controlsChanged(allControls, screen())
        }
        if (!(dial contentEquals zoomDial)) {
            zoomDial = dial
            host.zoomDialMoved()
        }
    }

    private fun followsControls(fitAt: Long, shownAt: Long): Boolean {
        val now = SystemClock.uptimeMillis()
        return WearMapNative.nativeFollowsControls((now - fitAt) / MS_PER_S, (now - shownAt) / MS_PER_S)
    }

    // The focus comes into the free area when it is not there, the map sliding to it. While it slides already, where it
    // goes is what is to be clear: the card that comes meanwhile turns the slide, not a second one after it.
    private fun keepFocusClear() {
        val (focusLat, focusLon) = focus ?: return
        val tileSize = host.tileSizePx
        val width = host.widthPx
        val height = host.heightPx
        if (tileSize == 0 || width == 0) return
        val camera = host.cameraToBe()
        val point = camera.toScreen(focusLat, focusLon, width, height, tileSize)
        val move = WearMapNative.nativeMoveClear(point, allControls, freeArea, screen(), isFocusLeast)
        if (move[0] == 0f && move[1] == 0f) return
        // Where it is to be on the map the slide leaves, turned as it is now.
        val slid =
            camera.centered()
                .showing(focusLat to focusLon, point[0] + move[0], point[1] + move[1], width, height, tileSize)
        host.slideTo(slid.lat, slid.lon)
    }

    private companion object {
        const val FREE_AREA_SIZE = 4
        const val MS_PER_S = 1000.0
    }
}

/** A button of [MapFit.zoomDial]: the middles of its target and of what is drawn in it. */
internal const val ZOOM_PLACE_SIZE = 4
