package app.organicmaps.wear.library

import android.location.Location
import java.io.ByteArrayOutputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.math.cos
import kotlin.math.pow

/** A bookmark of a list, its color ARGB. */
internal data class Bookmark(val name: String, val lat: Double, val lon: Double, val color: Int) {
    fun isAt(lat: Double, lon: Double) =
        kotlin.math.abs(this.lat - lat) < SAME && kotlin.math.abs(this.lon - lon) < SAME

    private companion object {
        // WatchLibrary.isSame: about 10 cm.
        const val SAME = 1e-6
    }
}

/** A track of a list: its parts, each of latitude and longitude pairs, drawn apart where it has gaps. */
internal class Track(val name: String, val color: Int, val parts: List<FloatArray>) {
    /** Meters along all its parts. */
    val meters: Double by lazy {
        parts.sumOf { part -> (2 until part.size step 2).sumOf { metersBetween(part, it - 2, it) } }
    }

    /** All of it as one line, to follow. */
    fun latLons(): FloatArray = parts.fold(FloatArray(0)) { all, part -> all + part }

    /** To its nearest point, as the trails nearby tell it: a far start is not where it is entered (G3). */
    fun metersFrom(lat: Double, lon: Double): Double? {
        // Flat, by the latitude's scale: which point is the nearest; its distance on the earth.
        val scale = cos(Math.toRadians(lat))
        var nearest: Pair<Float, Float>? = null
        var best = Double.MAX_VALUE
        for (part in parts) {
            for (i in 0 until part.size - 1 step 2) {
                val squared = (part[i] - lat).pow(2) + ((part[i + 1] - lon) * scale).pow(2)
                if (squared < best) {
                    best = squared
                    nearest = part[i] to part[i + 1]
                }
            }
        }
        val (toLat, toLon) = nearest ?: return null
        val result = FloatArray(1)
        Location.distanceBetween(lat, lon, toLat.toDouble(), toLon.toDouble(), result)
        return result[0].toDouble()
    }

    override fun equals(other: Any?) = other is Track && name == other.name && color == other.color &&
        parts.size == other.parts.size && parts.indices.all { parts[it].contentEquals(other.parts[it]) }

    override fun hashCode() = name.hashCode() * 31 + parts.sumOf { it.contentHashCode() }

    private fun metersBetween(line: FloatArray, from: Int, to: Int): Double {
        val result = FloatArray(1)
        Location.distanceBetween(
            line[from].toDouble(),
            line[from + 1].toDouble(),
            line[to].toDouble(),
            line[to + 1].toDouble(),
            result,
        )
        return result[0].toDouble()
    }
}

/** A list of bookmarks and tracks, as WatchBookmarks of the watchOS app: from the phone, or the watch's own. */
internal data class Collection(
    val id: Long,
    val name: String,
    val bookmarks: List<Bookmark>,
    val tracks: List<Track>,
) {
    /** All its points, to show them on the map. */
    fun latLons(): FloatArray = FloatArray(bookmarks.size * 2) {
        if (it % 2 == 0) bookmarks[it / 2].lat.toFloat() else bookmarks[it / 2].lon.toFloat()
    } +
        tracks.fold(FloatArray(0)) { all, track -> all + track.latLons() }

    fun write(): ByteArray {
        val out = ByteArrayOutputStream()
        fun raw(size: Int, fill: ByteBuffer.() -> Unit) {
            out.write(ByteBuffer.allocate(size).order(ByteOrder.LITTLE_ENDIAN).apply(fill).array())
        }
        fun text(value: String) {
            val bytes = value.toByteArray()
            raw(Int.SIZE_BYTES) { putInt(bytes.size) }
            out.write(bytes)
        }
        text(name)
        raw(Int.SIZE_BYTES) { putInt(bookmarks.size) }
        for (bookmark in bookmarks) {
            text(bookmark.name)
            raw(2 * Double.SIZE_BYTES + Int.SIZE_BYTES) {
                putDouble(bookmark.lat)
                putDouble(bookmark.lon)
                putInt(bookmark.color)
            }
        }
        raw(Int.SIZE_BYTES) { putInt(tracks.size) }
        for (track in tracks) {
            text(track.name)
            raw(2 * Int.SIZE_BYTES) {
                putInt(track.color)
                putInt(track.parts.size)
            }
            for (part in track.parts) {
                raw(Int.SIZE_BYTES + part.size * Float.SIZE_BYTES) {
                    putInt(part.size / 2)
                    part.forEach(::putFloat)
                }
            }
        }
        return out.toByteArray()
    }

    companion object {
        /** The layout of WearLibraryJni.cpp's nativeReadKml and of [write]; null for an empty buffer. */
        fun read(id: Long, bytes: ByteArray): Collection? {
            if (bytes.isEmpty()) return null
            val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
            val name = buffer.text()
            val bookmarks = List(buffer.int) { Bookmark(buffer.text(), buffer.double, buffer.double, buffer.int) }
            val tracks =
                List(buffer.int) {
                    Track(buffer.text(), buffer.int, List(buffer.int) { FloatArray(buffer.int * 2) { buffer.float } })
                }
            return Collection(id, name, bookmarks, tracks)
        }

        private fun ByteBuffer.text(): String = ByteArray(int).also(::get).decodeToString()
    }
}
