package app.organicmaps.wear.map

import kotlin.math.PI
import kotlin.math.atan
import kotlin.math.exp
import kotlin.math.ln
import kotlin.math.pow
import kotlin.math.tan

/** What the map shows: its center and fractional zoom, as wearable::Viewport; north up for now. */
internal data class MapCamera(val lat: Double, val lon: Double, val zoom: Double) {
    /**
     * The camera after the map is dragged by `dx`, `dy` screen pixels: the map follows the finger, the center
     * moves the other way. `tileSizePx` is the core's tile at zoom 0 for the whole world.
     */
    fun dragged(dx: Float, dy: Float, tileSizePx: Int): MapCamera {
        val unitsPerPx = MERCATOR_RANGE / (tileSizePx * 2.0.pow(zoom))
        val x = (lon - dx * unitsPerPx).coerceIn(-MERCATOR_MAX, MERCATOR_MAX)
        val y = (latToY(lat) + dy * unitsPerPx).coerceIn(-MERCATOR_MAX, MERCATOR_MAX)
        return copy(lat = yToLat(y), lon = x)
    }

    fun zoomedBy(delta: Double): MapCamera = copy(zoom = (zoom + delta).coerceIn(MIN_ZOOM, MAX_ZOOM))

    companion object {
        // wearable::WearableFramework::kMinZoom, kMaxZoom.
        const val MIN_ZOOM = 2.0
        const val MAX_ZOOM = 19.0

        // Organic Maps' mercator (geometry/mercator.hpp): x is the longitude, y spans the same 360 degrees.
        private const val MERCATOR_RANGE = 360.0
        private const val MERCATOR_MAX = 180.0

        fun latToY(lat: Double): Double = Math.toDegrees(ln(tan(PI / 4 + Math.toRadians(lat) / 2)))

        fun yToLat(y: Double): Double = Math.toDegrees(2 * atan(exp(Math.toRadians(y))) - PI / 2)
    }
}
