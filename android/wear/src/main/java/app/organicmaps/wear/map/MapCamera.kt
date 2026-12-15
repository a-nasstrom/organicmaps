package app.organicmaps.wear.map

import kotlin.math.PI
import kotlin.math.atan
import kotlin.math.cos
import kotlin.math.exp
import kotlin.math.ln
import kotlin.math.pow
import kotlin.math.sin
import kotlin.math.tan

/**
 * How the map is shown, as wearable::Viewport and the watchOS app's MapCamera: the center, the fractional zoom,
 * the direction at the top of the screen in degrees clockwise from the north, and the pixels below the middle of
 * the screen where the center is drawn. The conversions are the core's (WearableFramework::ToScreen, FromScreen).
 */
internal data class MapCamera(
    val lat: Double,
    val lon: Double,
    val zoom: Double,
    val heading: Double = 0.0,
    val centerOffsetPx: Float = 0f,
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
            (widthPx / 2.0 + dx * c + dy * s).toFloat(),
            (heightPx / 2.0 + centerOffsetPx - dx * s + dy * c).toFloat(),
        )
    }

    /** The point under screen pixels: latitude, longitude. */
    fun fromScreen(x: Float, y: Float, widthPx: Int, heightPx: Int, tileSizePx: Int): DoubleArray {
        val k = pxPerUnit(tileSizePx, zoom)
        val ax = x - widthPx / 2.0
        val ay = y - (heightPx / 2.0 + centerOffsetPx)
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
        val moved = copy(centerOffsetPx = 0f).fromScreen(-dx, -dy, 0, 0, tileSizePx)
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
