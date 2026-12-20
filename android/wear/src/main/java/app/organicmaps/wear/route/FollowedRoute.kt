package app.organicmaps.wear.route

import app.organicmaps.wear.core.SessionNative
import java.io.DataInputStream
import java.io.DataOutputStream
import java.io.File
import java.io.IOException

/**
 * The route a workout follows, kept beside its journal while it is followed: a workout recovered after the app was
 * killed takes it again from where the user is. The built line itself, so that roads, a trail, a track or a round trip
 * come back the same.
 */
internal class FollowedRoute(
    val type: RouteType,
    val name: String,
    val latLons: FloatArray,
    /** The stops not passed yet: told again on the way. */
    val stops: List<Navigator.Point> = emptyList(),
) {
    /**
     * From where the user is on, searched only forward from the journal's progress (wearable::GetResumeIndex): a loop
     * or an out-and-back killed near its start does not snap to its finish or its way back.
     */
    fun fromProgress(passedMeters: Double, userLat: Double, userLon: Double): FloatArray {
        val from = SessionNative.nativeResumeIndex(latLons, passedMeters, userLat, userLon)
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
                out.writeInt(stops.size)
                stops.forEach { stop ->
                    out.writeUTF(stop.name)
                    out.writeDouble(stop.lat)
                    out.writeDouble(stop.lon)
                }
            }
        } catch (e: IOException) {
            // The workout is recovered without its route.
            file.delete()
        }
    }

    companion object {
        private const val VERSION = 2

        /** Null without a file or with one of another version. */
        fun read(file: File): FollowedRoute? {
            if (!file.exists()) return null
            return try {
                DataInputStream(file.inputStream().buffered()).use { input ->
                    val version = input.readInt()
                    if (version !in 1..VERSION) return null
                    val type = RouteType.entries.getOrNull(input.readInt()) ?: return null
                    val name = input.readUTF()
                    val latLons = FloatArray(input.readInt()) { input.readFloat() }
                    // Version 1 kept no stops.
                    val stops =
                        if (version < 2) {
                            emptyList()
                        } else {
                            List(input.readInt()) {
                                Navigator.Point(input.readUTF(), input.readDouble(), input.readDouble())
                            }
                        }
                    FollowedRoute(type, name, latLons, stops).takeIf { latLons.size >= 4 }
                }
            } catch (e: IOException) {
                null
            }
        }
    }
}
