package app.organicmaps.wear.route

import app.organicmaps.wear.core.SessionNative
import app.organicmaps.wear.map.RouteParts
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
    /**
     * By the roads to its stops and finish: recovered, built anew from the user by the roads, as before the kill (C1);
     * a trail, a track or a file of an older version goes on along its line.
     */
    val isRoads: Boolean = false,
    val entry: Entry = Entry(),
) {
    /**
     * How its line is entered: [isNearest], at its nearest point, the first of the line, rather than at the start of
     * the trail or track; [approach], the way to it, shown after a kill on it until the first fix, empty without one;
     * [breaks], of a way back ([RouteData.breaks]), and [outingName] and [backMark], also of one
     * ([Navigator.Point]); [isStartMarked], [Navigator.wasStartMarked]; [knownRoads], of another way than the usual
     * one ([RouteData.knownRoads]): built anew without them the route turns back to it; [isOnApproach], its start not
     * reached yet, whether the workout waits for it or not; [isUnderWay] ([Course.OfTrack]).
     */
    @Suppress("LongParameterList")
    class Entry(
        val isNearest: Boolean = false,
        val approach: FloatArray = FloatArray(0),
        val breaks: DoubleArray = DoubleArray(0),
        val outingName: String? = null,
        val backMark: Int? = null,
        val isStartMarked: Boolean = false,
        val knownRoads: String = "",
        val isOnApproach: Boolean = false,
        val isUnderWay: Boolean = false,
    ) {
        constructor(navigator: Navigator, data: RouteData, isOnApproach: Boolean) :
            this(
                navigator.entersAtNearest,
                data.approach.line,
                data.breaks,
                navigator.destination?.outingName,
                navigator.destination?.backMark,
                navigator.wasStartMarked,
                data.knownRoads,
                isOnApproach,
                navigator.isUnderWay,
            )

        /** For the map. */
        val parts: RouteParts get() = if (breaks.isEmpty()) RouteParts.NONE else RouteParts(breaks)
    }

    val finish: Navigator.Point
        get() =
            Navigator.Point(
                name,
                latLons[latLons.size - 2].toDouble(),
                latLons.last().toDouble(),
                outingName = entry.outingName,
                backMark = entry.backMark,
            )

    /** How a recovered navigation goes on (wearable::ResumeCourse): by the roads, through [start] first, or [line]. */
    class ResumeCourse(
        val byRoads: Boolean,
        val start: Pair<Double, Double>?,
        val line: FloatArray,
        val hasApproach: Boolean,
        private val isUnderWay: Boolean = false,
    ) {
        /** Its line begins where it was entered: never chosen anew by the nearest point (review 9 P1-4). */
        val course: Course
            get() =
                if (byRoads) {
                    Course.Roads
                } else {
                    Course.OfTrack(line, hasApproach, fromStart = true, isNamed = false, isUnderWay)
                }
    }

    /**
     * The core's one decision for both watches (wearable::GetResumeCourse): by the roads built again from the user, as
     * a reroute; a trail or a track from where the user is on it, searched only forward from the journal's progress,
     * with no approach; killed on the approach ([isOnApproach]), through the route's start or along the whole line
     * again.
     */
    fun resumeCourse(isOnApproach: Boolean, passedMeters: Double, userLat: Double, userLon: Double): ResumeCourse {
        val values =
            SessionNative.nativeResumeCourse(latLons, isRoads, isOnApproach, passedMeters, userLat, userLon)
        return ResumeCourse(
            byRoads = values[BY_ROADS] != 0f,
            start = if (values[HAS_START] != 0f) values[START_LAT].toDouble() to values[START_LON].toDouble() else null,
            line = values.copyOfRange(LINE, values.size),
            hasApproach = values[HAS_APPROACH] != 0f,
            isUnderWay = entry.isUnderWay,
        )
    }

    /**
     * A way back with breaks goes on by its own rest: the ways over them are found anew (wearable::GetResumeWayBack).
     * Null for any other route.
     */
    fun resumeWayBack(passedMeters: Double, userLat: Double, userLon: Double): WayBack? {
        if (entry.breaks.isEmpty()) return null
        return WayBack
            .read(SessionNative.nativeResumeWayBack(latLons, entry.breaks, passedMeters, userLat, userLon))
            ?.takeIf { it.line.isNotEmpty() }
    }

    fun write(file: File) {
        try {
            DataOutputStream(file.outputStream().buffered()).use { out ->
                out.writeInt(VERSION)
                out.writeInt(type.code)
                out.writeUTF(name)
                out.writeInt(latLons.size)
                latLons.forEach(out::writeFloat)
                out.writeInt(stops.size)
                stops.forEach { stop ->
                    out.writeUTF(stop.name)
                    out.writeDouble(stop.lat)
                    out.writeDouble(stop.lon)
                }
                out.writeBoolean(isRoads)
                out.writeBoolean(entry.isNearest)
                out.writeInt(entry.approach.size)
                entry.approach.forEach(out::writeFloat)
                out.writeInt(entry.breaks.size)
                entry.breaks.forEach(out::writeDouble)
                out.writeBoolean(entry.outingName != null)
                entry.outingName?.let(out::writeUTF)
                out.writeInt(entry.backMark ?: NO_MARK)
                out.writeBoolean(entry.isStartMarked)
                // Of a long route longer than writeUTF takes.
                val roads = entry.knownRoads.encodeToByteArray()
                out.writeInt(roads.size)
                out.write(roads)
                out.writeBoolean(entry.isOnApproach)
                out.writeBoolean(entry.isUnderWay)
            }
        } catch (ignored: IOException) {
            // The workout is recovered without its route.
            file.delete()
        }
    }

    companion object {
        private const val VERSION = 11
        private const val NO_MARK = -1

        // SessionNative.nativeResumeCourse's layout.
        private const val BY_ROADS = 0
        private const val HAS_START = 1
        private const val START_LAT = 2
        private const val START_LON = 3
        private const val HAS_APPROACH = 4
        private const val LINE = 5

        /** Null without a file or with one of another version. */
        fun read(file: File): FollowedRoute? {
            if (!file.exists()) return null
            return try {
                DataInputStream(file.inputStream().buffered()).use { input ->
                    val version = input.readInt()
                    if (version !in 1..VERSION) return null
                    val type = RouteType.of(input.readInt()) ?: return null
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
                    // Versions before 3 went on along the line.
                    val isRoads = version >= 3 && input.readBoolean()
                    FollowedRoute(type, name, latLons, stops, isRoads, readEntry(input, version))
                        .takeIf { latLons.size >= 4 }
                }
            } catch (ignored: IOException) {
                // Not readable: the workout goes on without its route.
                null
            }
        }

        // Older versions kept less.
        private fun readEntry(input: DataInputStream, version: Int): Entry = Entry(
            isNearest = version >= 4 && input.readBoolean(),
            approach = FloatArray(if (version >= 5) input.readInt() else 0) { input.readFloat() },
            breaks = DoubleArray(if (version >= 6) input.readInt() else 0) { input.readDouble() },
            outingName = if (version >= 7 && input.readBoolean()) input.readUTF() else null,
            backMark = if (version >= 8) input.readInt().takeIf { it != NO_MARK } else null,
            isStartMarked = version >= 9 && input.readBoolean(),
            knownRoads = ByteArray(if (version >= 10) input.readInt() else 0).also(input::readFully).decodeToString(),
            isOnApproach = version >= 11 && input.readBoolean(),
            isUnderWay = version >= 11 && input.readBoolean(),
        )
    }
}
