package app.organicmaps.wear.map

import android.os.SystemClock
import kotlin.math.PI
import kotlin.math.atan
import kotlin.math.cos
import kotlin.math.exp
import kotlin.math.ln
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
) {
    /** Screen pixels of a point on a screen of `widthPx` x `heightPx`; `tileSizePx` is the core's tile size. */
    fun toScreen(lat: Double, lon: Double, widthPx: Int, heightPx: Int, tileSizePx: Int): FloatArray {
        val k = pxPerUnit(tileSizePx, zoom)
        val dx = (lon - this.lon) * k
        val dy = (latToY(this.lat) - latToY(lat)) * k
        val h = Math.toRadians(heading)
        val c = cos(h)
        val s = sin(h)
        return floatArrayOf(
            (widthPx / 2.0 + centerOffsetXPx + dx * c + dy * s).toFloat(),
            (heightPx / 2.0 + centerOffsetYPx - dx * s + dy * c).toFloat(),
        )
    }

    /** The point under screen pixels: latitude, longitude. */
    fun fromScreen(x: Float, y: Float, widthPx: Int, heightPx: Int, tileSizePx: Int): DoubleArray {
        val k = pxPerUnit(tileSizePx, zoom)
        val ax = x - (widthPx / 2.0 + centerOffsetXPx)
        val ay = y - (heightPx / 2.0 + centerOffsetYPx)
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
     * The camera after the map is dragged by `dx`, `dy` screen pixels: the map follows the finger, the center
     * moves the other way, as MWMWatchMap.centerByDragging.
     */
    fun dragged(dx: Float, dy: Float, tileSizePx: Int): MapCamera {
        val moved = copy(centerOffsetXPx = 0f, centerOffsetYPx = 0f).fromScreen(-dx, -dy, 0, 0, tileSizePx)
        return copy(lat = moved[0], lon = moved[1])
    }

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
    fun camera(lat: Double, lon: Double, zoom: Double) = MapCamera(lat, lon, zoom, heading, offsetX, offsetY)

    /** On the way here from a camera, turned to [heading] and this share of the way done. */
    fun reached(from: MapCamera, heading: Double, share: Double) = FollowedView(
        heading,
        from.centerOffsetXPx + (offsetX - from.centerOffsetXPx) * share.toFloat(),
        from.centerOffsetYPx + (offsetY - from.centerOffsetYPx) * share.toFloat(),
    )

    companion object {
        /** The position's place as fractions of the screen, the core's (WearMapNative.nativeFollowedAnchor). */
        fun at(heading: Double, anchor: DoubleArray, widthPx: Int, heightPx: Int) = FollowedView(
            heading,
            ((anchor[0] - 0.5) * widthPx).toFloat(),
            ((anchor[1] - 0.5) * heightPx).toFloat(),
        )
    }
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

    private companion object {
        const val EASE_POWER = 3.0
    }
}
