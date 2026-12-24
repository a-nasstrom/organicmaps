package app.organicmaps.wear.map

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
    }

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

/** How the mark looks (wearable::PickMarkLook). */
internal enum class PickMarkLook {
    RING,
    PIN,
    BRACKETS,
    CROSSHAIR,
}

/** A part of the mark, drawn over the ones before it, as on watchOS (wearable::PickMarkPart). */
internal class PickMarkPart(
    val color: Int,
    /** In dp, 0 for a filled shape; the ends and the joins are round. */
    val width: Float,
    val isClosed: Boolean,
    /** From the point the mark tells, x and y in turn, in dp. */
    val points: FloatArray,
) {
    companion object {
        fun read(bytes: ByteArray): List<PickMarkPart> {
            val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
            return List(buffer.int) {
                PickMarkPart(
                    color = buffer.int,
                    width = buffer.float,
                    isClosed = buffer.get().toInt() != 0,
                    points = FloatArray(2 * buffer.int) { buffer.float },
                )
            }
        }
    }
}
