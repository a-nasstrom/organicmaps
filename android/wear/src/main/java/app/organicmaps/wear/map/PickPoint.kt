package app.organicmaps.wear.map

import androidx.compose.ui.geometry.Offset
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.route.Navigator
import java.nio.ByteBuffer
import java.nio.ByteOrder

/** What the mark in the middle of the map is drawn to while a point is chosen (wearable::PickedPoint). */
internal data class PickedPoint(
    val kind: Kind,
    /** May be empty: a junction of nameless ways, a point. */
    val name: String,
    /** Of what is under the mark, not the mark's: the map slides there once it stops. */
    val lat: Double,
    val lon: Double,
    /** The distance from the user, or the coordinates while the position is not known. */
    val detail: String,
    /** A map object with a place page. */
    val isObject: Boolean,
) {
    enum class Kind {
        POINT,
        PLACE,
        JUNCTION,

        /** Of the route, that may be taken out. */
        STOP,

        /** The point the direction to which is shown, to clear it. */
        DIRECTION,
    }

    /** The map slides to it. */
    val hasTarget: Boolean get() = kind != Kind.POINT

    companion object {
        fun read(bytes: ByteArray): PickedPoint {
            val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
            return PickedPoint(
                kind = Kind.entries[buffer.get().toInt()],
                name = buffer.string(),
                lat = buffer.double,
                lon = buffer.double,
                detail = buffer.string(),
                isObject = buffer.get().toInt() != 0,
            )
        }
    }
}

/**
 * What the mark over this point of the map is drawn to by the last frame, at the camera's `zoom`, or to one of the
 * route's `stops`, or to the point the direction to which is shown; null before a frame. The answer comes on the main
 * thread.
 */
@Suppress("LongParameterList")
internal fun MapRenderer.pickPoint(
    lat: Double,
    lon: Double,
    zoom: Double,
    position: Pair<Double, Double>?,
    stops: List<Navigator.Point> = emptyList(),
    onResult: (PickedPoint?) -> Unit,
) = ask(onResult) { map ->
    val (positionLat, positionLon) = position ?: (Double.NaN to Double.NaN)
    if (hasFrame) {
        val points = stops.flatMap { listOf(it.lat, it.lon) }.toDoubleArray()
        val names = stops.map { it.name }.toTypedArray()
        val shown = direction.shown
        val target = shown?.let { doubleArrayOf(it.lat, it.lon) } ?: doubleArrayOf()
        val name = shown?.name.orEmpty()
        PickedPoint.read(
            WearMapNative.nativePick(map, lat, lon, zoom, positionLat, positionLon, points, names, target, name),
        )
    } else {
        null
    }
}

/** Another choice begins. */
internal fun MapRenderer.resetPick() = ask(onResult = {}, WearMapNative::nativeResetPick)

/** A part of the mark, drawn over the ones before it, as on watchOS (wearable::PickMarkPart). */
internal class PickMarkPart(
    val color: Int,
    /** In dp, 0 for a filled shape. */
    val width: Float,
    /** Closed, from the point the mark tells, x and y in turn, in dp. */
    val points: FloatArray,
) {
    companion object {
        fun read(bytes: ByteArray): List<PickMarkPart> {
            val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
            return List(buffer.int) {
                PickMarkPart(
                    color = buffer.int,
                    width = buffer.float,
                    points = FloatArray(2 * buffer.int) { buffer.float },
                )
            }
        }
    }
}

/** Where the mark of the point being chosen stands, in pixels, and whether it is on something. */
internal class PickMark(val x: Float, val y: Float, val hasTarget: Boolean) {
    companion object {
        /** In the middle of what is seen of the map, as the ring of scale's: x and y in pixels. */
        fun place(widthPx: Int, heightPx: Int, isRound: Boolean, panelWidth: Double): Offset {
            val (x, y) =
                WearMapNative.nativeScaleRingRoom(widthPx, heightPx, isRound, panelWidth, followed = null)
            return Offset(x.toFloat(), y.toFloat())
        }
    }
}
