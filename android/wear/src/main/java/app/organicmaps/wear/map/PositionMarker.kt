package app.organicmaps.wear.map

import android.location.Location
import app.organicmaps.wear.core.GlideNative
import app.organicmaps.wear.core.WearMapNative

/**
 * Which mark is at the position and its glide to the latest one, by the core as on watchOS (wearable::PositionMarker):
 * on an outing the arrow where the user goes, moving or standing; without one the dot and the arrow's tip where the
 * watch looks, which grows into the arrow as an outing begins.
 */
internal class PositionMarker {
    private val marker = WearMapNative.nativeMarkerCreate()

    /** The latest mark is shown. */
    val isSettled: Boolean get() = WearMapNative.nativeMarkerIsSettled(marker)

    /** The way's course negative when not known; on a map turned with the user the arrow looks up. */
    fun aim(isOuting: Boolean, wayCourse: Double, heading: PositionHeading, isMapTurned: Boolean) =
        WearMapNative.nativeMarkerAim(marker, isOuting, wayCourse, heading.look ?: -1.0, heading.lastWay, isMapTurned)

    /** The latest fix's accuracy, also of one nothing else takes; whether the circle changed. */
    fun setAccuracy(location: Location): Boolean {
        val meters = if (location.hasAccuracy()) location.accuracy.toDouble() else 0.0
        return WearMapNative.nativeMarkerSetAccuracy(marker, meters, location.elapsedRealtimeNanos / NS_PER_S)
    }

    /** One step of the glide; true once the latest mark is shown. */
    fun step(seconds: Double): Boolean {
        WearMapNative.nativeMarkerStep(marker, seconds)
        return isSettled
    }

    fun jump() = step(Double.POSITIVE_INFINITY)

    /** See [Glide]. */
    fun pause(
        drawn: GlidePicture,
        next: GlidePicture,
        heading: PositionHeading,
        aim: GlideAim,
        screen: GlideScreen,
    ): Double = heading.read { native, now ->
        GlideNative.nativePause(drawn.values, next.values, native, marker, aim.values, now, screen.values)
    }

    /** The steps of a pause, between these seconds ago. */
    fun stepAgo(from: Double, to: Double, heading: PositionHeading, aim: GlideAim) = heading.read { native, now ->
        GlideNative.nativeStep(marker, native, aim.values, now - from, now - to)
    }

    /** The mark at the place, on a map turned by [mapHeading]. */
    fun at(place: Pair<Double, Double>, view: View, mapHeading: Double, isDimmed: Boolean): PositionMark {
        val mark = WearMapNative.nativeMarkerGet(marker, view.ordinal)
        return PositionMark(
            lat = place.first,
            lon = place.second,
            accuracyMeters = mark[5],
            dotRadius = mark[0].toFloat(),
            arrowSize = mark[1].toFloat(),
            arrowOffset = mark[2].toFloat(),
            angle = (mark[3] - mapHeading).toFloat(),
            edge = mark[4].toFloat(),
            isDimmed = isDimmed,
        )
    }

    private companion object {
        const val NS_PER_S = 1e9
    }
}
