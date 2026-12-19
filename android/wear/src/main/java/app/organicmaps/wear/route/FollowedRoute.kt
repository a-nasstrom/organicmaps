package app.organicmaps.wear.route

import java.io.DataInputStream
import java.io.DataOutputStream
import java.io.File
import java.io.IOException

/**
 * The route a workout follows, kept beside its journal while it is followed: a workout recovered after the app was
 * killed takes it again from where the user is. The built line itself, so that roads, a trail, a track or a round trip
 * come back the same.
 */
internal class FollowedRoute(val type: RouteType, val name: String, val latLons: FloatArray) {
    /** From the point of the line nearest to the user on, so that the guidance does not lead back to its start. */
    fun fromNearest(distance: (Double, Double) -> Float): FloatArray {
        val count = latLons.size / 2
        val nearest =
            (0 until count).minByOrNull { distance(latLons[it * 2].toDouble(), latLons[it * 2 + 1].toDouble()) }
        // The finish itself: a line of one point is none.
        val from = minOf(nearest ?: 0, count - 2).coerceAtLeast(0)
        return latLons.copyOfRange(from * 2, latLons.size)
    }

    fun write(file: File) {
        try {
            DataOutputStream(file.outputStream().buffered()).use { out ->
                out.writeInt(VERSION)
                out.writeInt(type.ordinal)
                out.writeUTF(name)
                out.writeInt(latLons.size)
                latLons.forEach(out::writeFloat)
            }
        } catch (e: IOException) {
            // The workout is recovered without its route.
            file.delete()
        }
    }

    companion object {
        private const val VERSION = 1

        /** Null without a file or with one of another version. */
        fun read(file: File): FollowedRoute? {
            if (!file.exists()) return null
            return try {
                DataInputStream(file.inputStream().buffered()).use { input ->
                    if (input.readInt() != VERSION) return null
                    val type = RouteType.entries.getOrNull(input.readInt()) ?: return null
                    val name = input.readUTF()
                    val latLons = FloatArray(input.readInt()) { input.readFloat() }
                    FollowedRoute(type, name, latLons).takeIf { latLons.size >= 4 }
                }
            } catch (e: IOException) {
                null
            }
        }
    }
}
