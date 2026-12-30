package app.organicmaps.wear.route

import app.organicmaps.wear.core.RouteEndsNative
import app.organicmaps.wear.map.string
import java.io.ByteArrayOutputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder

/**
 * A planned route of points as its overview lists them (wearable::RoutePoints): without a [start] from the user,
 * without a [finish] it is still to be chosen.
 */
internal data class RoutePoints(
    val start: Navigator.Point?,
    val stops: List<Navigator.Point>,
    val finish: Navigator.Point?,
) {
    /** With its end chosen, by the core's rule (wearable::SetRouteEnd); [picked] on the map, found or of the marks. */
    fun setting(end: RouteEnd, choice: EndChoice, picked: Navigator.Point?, user: Navigator.Point?): RoutePoints = read(
        RouteEndsNative.nativeSet(bytes(), end.ordinal, choice.ordinal, picked.orNoBytes(), user.orNoBytes()),
    )

    /** The other way round (wearable::GetReversed); null when there is nothing to turn. */
    fun reversed(user: Navigator.Point?): RoutePoints? =
        RouteEndsNative.nativeReversed(bytes(), user.orNoBytes()).takeIf { it.isNotEmpty() }?.let(::read)

    fun rows(end: RouteEnd, user: Navigator.Point?, canLocate: Boolean): List<EndRow> =
        EndRow.readAll(RouteEndsNative.nativeRows(end.ordinal, bytes(), user.orNoBytes(), canLocate))

    /** The layout of WearDraftJni.cpp: each end after a byte whether it is there. */
    fun bytes(): ByteArray {
        val out = PointBytes()
        out.known(start)
        out.int(stops.size)
        stops.forEach(out::point)
        out.known(finish)
        return out.take()
    }

    companion object {
        fun read(bytes: ByteArray): RoutePoints {
            val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
            return RoutePoints(buffer.known(), buffer.points(), buffer.known())
        }

        private fun ByteBuffer.known() = if (flag()) point() else null
    }
}

/**
 * What is chosen from the overview: the start, the finish or one more place after it; of a round trip to look for its
 * start and what it goes towards (wearable::RouteEnd).
 */
internal enum class RouteEnd {
    START,
    FINISH,
    NEXT,
    LOOP_START,
    LOOP_TOWARDS,
    ;

    /** Of a round trip to look for, not of the planned route (wearable::IsOfLoop). */
    val isOfLoop: Boolean get() = this == LOOP_START || this == LOOP_TOWARDS
}

/** Where from (wearable::EndChoice). */
internal enum class EndChoice { MY_LOCATION, OTHER_END, ON_MAP, SEARCH, MARKS }

/** One of the list for an end; [name] and [letter] of the point at the route's other end. */
internal data class EndRow(val choice: EndChoice, val isInUse: Boolean, val name: String, val letter: String) {
    companion object {
        /** The layout of RouteEndsNative.nativeRows. */
        fun readAll(bytes: ByteArray): List<EndRow> {
            val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
            return List(buffer.int) {
                EndRow(EndChoice.entries[buffer.get().toInt()], buffer.flag(), buffer.string(), buffer.string())
            }
        }
    }
}

/** Its latitude, longitude and name. */
internal fun Navigator.Point.bytes(): ByteArray = PointBytes().also { it.point(this) }.take()

private fun Navigator.Point?.orNoBytes() = this?.bytes() ?: ByteArray(0)

internal fun ByteBuffer.flag(): Boolean = get().toInt() != 0

internal fun ByteBuffer.points(): List<Navigator.Point> = List(int) { point() }

private fun ByteBuffer.point(): Navigator.Point {
    val lat = double
    val lon = double
    return Navigator.Point(string(), lat, lon)
}

// Little endian, as the core reads them.
private class PointBytes {
    private val out = ByteArrayOutputStream()

    fun int(value: Int) = put(Int.SIZE_BYTES) { putInt(value) }

    fun point(point: Navigator.Point) {
        put(2 * Double.SIZE_BYTES) { putDouble(point.lat).putDouble(point.lon) }
        val name = point.name.toByteArray()
        int(name.size)
        out.write(name, 0, name.size)
    }

    fun known(point: Navigator.Point?) {
        out.write(if (point == null) 0 else 1)
        point?.let(::point)
    }

    fun take(): ByteArray = out.toByteArray()

    private fun put(size: Int, write: ByteBuffer.() -> Unit) {
        val buffer = ByteBuffer.allocate(size).order(ByteOrder.LITTLE_ENDIAN).apply(write)
        out.write(buffer.array(), 0, size)
    }
}
