package app.organicmaps.wear.map

import android.os.SystemClock
import androidx.compose.ui.geometry.Offset
import kotlin.math.PI
import kotlin.math.atan
import kotlin.math.cos
import kotlin.math.exp
import kotlin.math.hypot
import kotlin.math.ln
import kotlin.math.max
import kotlin.math.min
import kotlin.math.pow
import kotlin.math.sin
import kotlin.math.tan

/**
 * How the map is shown, as wearable::Viewport and the watchOS app's MapCamera: the center, the fractional zoom,
 * the direction at the top of the screen in degrees clockwise from the north, and the pixels right of and below the
 * middle of the screen where the center is drawn. The conversions are the core's (WearableFramework::ToScreen,
 * FromScreen).
 */
internal data class MapCamera(
    val lat: Double,
    val lon: Double,
    val zoom: Double,
    val heading: Double = 0.0,
    val centerOffsetXPx: Float = 0f,
    val centerOffsetYPx: Float = 0f,
    /** Around the center's place. */
    val tilt: MapTilt = MapTilt.FLAT,
) {
    /** Screen pixels of a point on a screen of `widthPx` x `heightPx`; `tileSizePx` is the core's tile size. */
    fun toScreen(lat: Double, lon: Double, widthPx: Int, heightPx: Int, tileSizePx: Int): FloatArray {
        val k = pxPerUnit(tileSizePx, zoom)
        val dx = (lon - this.lon) * k
        val dy = (latToY(this.lat) - latToY(lat)) * k
        val h = Math.toRadians(heading)
        val c = cos(h)
        val s = sin(h)
        val (x, y) = tilt.project(dx * c + dy * s, -dx * s + dy * c)
        return floatArrayOf(
            (widthPx / 2.0 + centerOffsetXPx + x).toFloat(),
            (heightPx / 2.0 + centerOffsetYPx + y).toFloat(),
        )
    }

    /** The point under screen pixels: latitude, longitude. */
    fun fromScreen(x: Float, y: Float, widthPx: Int, heightPx: Int, tileSizePx: Int): DoubleArray {
        val k = pxPerUnit(tileSizePx, zoom)
        val (ax, ay) =
            tilt.unproject(x - (widthPx / 2.0 + centerOffsetXPx), y - (heightPx / 2.0 + centerOffsetYPx))
        val h = Math.toRadians(heading)
        val c = cos(h)
        val s = sin(h)
        val dx = ax * c - ay * s
        val dy = ax * s + ay * c
        val mx = (lon + dx / k).coerceIn(-MERCATOR_MAX, MERCATOR_MAX)
        val my = (latToY(lat) - dy / k).coerceIn(-MERCATOR_MAX, MERCATOR_MAX)
        return doubleArrayOf(yToLat(my), mx)
    }

    /**
     * The camera after the flat map is dragged by `dx`, `dy` pixels: the center moves the other way, as
     * MWMWatchMap.centerByDragging.
     */
    fun dragged(dx: Float, dy: Float, tileSizePx: Int): MapCamera {
        val moved =
            copy(centerOffsetXPx = 0f, centerOffsetYPx = 0f, tilt = MapTilt.FLAT).fromScreen(-dx, -dy, 0, 0, tileSizePx)
        return copy(lat = moved[0], lon = moved[1])
    }

    /** The camera that shows the point, its latitude and longitude, at these pixels, however the map is leaned. */
    @Suppress("LongParameterList")
    fun showing(
        point: Pair<Double, Double>,
        x: Float,
        y: Float,
        widthPx: Int,
        heightPx: Int,
        tileSizePx: Int,
    ): MapCamera {
        val (dx, dy) = tilt.unproject(x - (widthPx / 2.0 + centerOffsetXPx), y - (heightPx / 2.0 + centerOffsetYPx))
        return copy(lat = point.first, lon = point.second).dragged(dx.toFloat(), dy.toFloat(), tileSizePx)
    }

    /** Where it goes: the center, null when it stays, latitude and longitude, the zoom and the tilt. */
    fun goingTo(center: Pair<Double, Double>?, zoom: Double, tilt: MapTilt): MapCamera =
        copy(lat = center?.first ?: lat, lon = center?.second ?: lon, zoom = zoom, tilt = tilt)

    /** Not following the position any more: the center in the screen's middle, turned and leaned as it was. */
    fun centered(): MapCamera = copy(centerOffsetXPx = 0f, centerOffsetYPx = 0f)

    fun zoomedBy(delta: Double): MapCamera = copy(zoom = (zoom + delta).coerceIn(MIN_ZOOM, MAX_ZOOM))

    companion object {
        // wearable::WearableFramework::kMinZoom, kMaxZoom.
        const val MIN_ZOOM = 2.0
        const val MAX_ZOOM = 19.0

        // Organic Maps' mercator (geometry/mercator.hpp): x is the longitude, y spans the same 360 degrees.
        private const val MERCATOR_RANGE = 360.0
        private const val MERCATOR_MAX = 180.0

        /** Pixels per mercator degree: a tile of `tileSizePx` at zoom z is the world's width / 2^z. */
        fun pxPerUnit(tileSizePx: Int, zoom: Double): Double = tileSizePx * 2.0.pow(zoom) / MERCATOR_RANGE

        fun latToY(lat: Double): Double = Math.toDegrees(ln(tan(PI / 4 + Math.toRadians(lat) / 2)))

        fun yToLat(y: Double): Double = Math.toDegrees(2 * atan(exp(Math.toRadians(y))) - PI / 2)

        /** The shortest signed turn from one angle to another, degrees in [-180, 180), as MapModel.swift turns. */
        fun angleDifference(from: Double, to: Double): Double = (to - from + 540.0).mod(360.0) - 180.0
    }
}

/** How the map is turned while it follows the position, and where its center is drawn: pixels from the middle. */
internal class FollowedView(val heading: Double, private val offsetX: Float, private val offsetY: Float) {
    fun camera(lat: Double, lon: Double, zoom: Double, tilt: MapTilt) =
        MapCamera(lat, lon, zoom, heading, offsetX, offsetY, tilt)

    /** On the way here from a camera, turned to [heading] and this share of the way done. */
    fun reached(from: MapCamera, heading: Double, share: Double) = FollowedView(
        heading,
        from.centerOffsetXPx + (offsetX - from.centerOffsetXPx) * share.toFloat(),
        from.centerOffsetYPx + (offsetY - from.centerOffsetYPx) * share.toFloat(),
    )

    /** Whether the center is drawn this many pixels from the screen's middle. */
    fun isAt(offset: Offset): Boolean = offsetX == offset.x && offsetY == offset.y

    /** This share of the way of the center to its place done, pixels from the screen's middle; turned as it is. */
    fun toward(offset: Offset, share: Double): FollowedView {
        val done = share.toFloat()
        return FollowedView(heading, offsetX + (offset.x - offsetX) * done, offsetY + (offset.y - offsetY) * done)
    }

    /** The center's place on the screen, x and y in pixels. */
    fun place(widthPx: Int, heightPx: Int) = floatArrayOf(widthPx / 2f + offsetX, heightPx / 2f + offsetY)

    companion object {
        /** Following nothing, as the map starts and shows an area. */
        val NORTH_UP = FollowedView(0.0, 0f, 0f)

        /** The position's place as fractions of the screen, the core's (WearMapNative.nativeFollowedAnchor). */
        fun at(heading: Double, anchor: DoubleArray, widthPx: Int, heightPx: Int) = FollowedView(
            heading,
            ((anchor[0] - 0.5) * widthPx).toFloat(),
            ((anchor[1] - 0.5) * heightPx).toFloat(),
        )
    }
}

/** The map's flights to where the app or a button sends it. */
internal class Flights {
    /**
     * With the system's animations reduced. The position and the turns along the way glide on: what moves is the user,
     * and by jumps they would be harder to follow.
     */
    var areAtOnce = false

    /** Of one begun now, in the uptime; or long ago, for its first step to be its last. */
    val start: Long get() = if (areAtOnce) 0 else SystemClock.uptimeMillis()
}

/** Back to the position from where the map was, begun at [start] of the uptime. */
internal class Returning(val from: MapCamera, private val start: Long, private val millis: Long) {
    /** The share of the way done now. */
    val share: Double
        get() {
            val time = min((SystemClock.uptimeMillis() - start).toDouble() / millis, 1.0)
            // Ease out, as the zoom and the panning.
            return 1 - (1 - time).pow(EASE_POWER)
        }

    /** The center on the way to the position. */
    fun center(lat: Double, lon: Double): Pair<Double, Double> {
        val done = share
        return (from.lat + (lat - from.lat) * done) to (from.lon + (lon - from.lon) * done)
    }

    companion object {
        private const val EASE_POWER = 3.0
        private const val SCREENS_PER_S = 7.0
        private const val MAX_S = 1.5
        private const val MS_PER_S = 1000

        /** In place, and the least of any. */
        const val MIN_MS = 350

        /** In place: only what the turned map changes. */
        fun turning(from: MapCamera) = Returning(from, SystemClock.uptimeMillis(), MIN_MS.toLong())

        /** To the point of the map, latitude and longitude; null when it is too far to glide there. */
        fun of(
            from: MapCamera,
            target: Pair<Double, Double>,
            widthPx: Int,
            heightPx: Int,
            tileSizePx: Int,
        ): Returning? {
            val point = from.toScreen(target.first, target.second, widthPx, heightPx, tileSizePx)
            val dx = point[0] - widthPx / 2.0 - from.centerOffsetXPx
            val dy = point[1] - heightPx / 2.0 - from.centerOffsetYPx
            val seconds = max(MIN_MS.toDouble() / MS_PER_S, hypot(dx, dy) / min(widthPx, heightPx) / SCREENS_PER_S)
            if (seconds > MAX_S) return null
            return Returning(from, SystemClock.uptimeMillis(), (seconds * MS_PER_S).toLong())
        }
    }
}

// How much of the way is behind, easing out over the time.
private fun easedShare(start: Long, now: Long, millis: Double): Double {
    val left = 1 - min((now - start) / millis, 1.0)
    return 1 - left * left * left
}

/** The zoom going to another, begun at the uptime. */
internal class ZoomAnimation(
    private val from: Double,
    val to: Double,
    private val start: Long,
    val isByHand: Boolean,
) {
    /** The zoom now and whether it is there. */
    fun at(now: Long): Pair<Double, Boolean> {
        val share = easedShare(start, now, MILLIS)
        return from + (to - from) * share to (share >= 1)
    }

    private companion object {
        const val MILLIS = 300.0
    }
}

/**
 * The map panned to a point, its latitude and longitude, begun at the uptime; shown as [view] then, its center comes to
 * its place on the screen meanwhile. Without a point only that: the finger may move the map on.
 */
internal class Slide(
    private val from: Pair<Double, Double>,
    val view: FollowedView,
    val to: Pair<Double, Double>?,
    private val start: Long,
) {
    /** The share of the way done, 1 once it is there. */
    fun share(now: Long): Double = easedShare(start, now, MILLIS)

    /** Null when the center does not move. */
    fun center(share: Double): Pair<Double, Double>? =
        to?.let { from.first + (it.first - from.first) * share to from.second + (it.second - from.second) * share }

    private companion object {
        const val MILLIS = 350.0
    }
}
