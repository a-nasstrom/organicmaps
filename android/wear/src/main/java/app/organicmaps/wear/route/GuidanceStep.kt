package app.organicmaps.wear.route

import android.content.Context
import app.organicmaps.wear.R
import app.organicmaps.wear.map.MapIcon
import app.organicmaps.wear.ui.PlaceTexts
import app.organicmaps.wear.ui.daylightText

/**
 * What to do now while navigating, told in the same words over the map, on the dimmed screen and on the watch face.
 */
internal sealed class GuidanceStep(val icon: Int, val tone: Tone) {
    /** How it is colored: to go on or something good, to look at, wrong, a place by its kind. */
    enum class Tone { GOOD, NOTICE, WARNING, PLACE }

    /** A place's of the map, in place of [icon]. */
    open val mapIcon: MapIcon? get() = null

    data object Rerouting : GuidanceStep(R.drawable.ic_turn_roundabout, Tone.NOTICE)

    data object RouteStart : GuidanceStep(R.drawable.ic_route_start, Tone.GOOD)

    data object StopReached : GuidanceStep(R.drawable.ic_check, Tone.GOOD)

    /** The way back ended at its mark; the outing goes on. */
    data object MarkReached : GuidanceStep(R.drawable.ic_check, Tone.GOOD)

    /** The next stop is behind: whether to skip it, by its letter on the map, and how far it is. */
    data class StopMissed(val letter: String, val meters: Double) : GuidanceStep(R.drawable.ic_skip_stop, Tone.NOTICE)

    data object WrongWay : GuidanceStep(R.drawable.ic_turn_u_left, Tone.NOTICE)

    /** The way back to the route ahead: how far, and which way from the north, negative when not known. */
    data class OffRoute(val meters: Double, val course: Double) : GuidanceStep(R.drawable.ic_error, Tone.WARNING)

    data class Daylight(val daylight: Navigator.Daylight) :
        GuidanceStep(R.drawable.ic_operating_hours, if (daylight.isDark) Tone.WARNING else Tone.NOTICE)

    /** A place ahead came near. */
    data class Near(val point: AheadPoint) : GuidanceStep(point.kind.sign ?: R.drawable.ic_mark, Tone.PLACE) {
        override val mapIcon get() = MapIcon.of(point.kind)
    }

    data class NextTurn(val state: NavigationState) : GuidanceStep(state.turn.icon, Tone.GOOD)

    fun text(context: Context): String = when (this) {
        Rerouting -> context.getString(R.string.watch_rerouting)

        RouteStart -> context.getString(R.string.watch_route_start)

        StopReached -> context.getString(R.string.watch_stop_reached)

        MarkReached -> context.getString(R.string.trip_finished)

        is StopMissed -> context.getString(R.string.watch_skip_stop, letter) + SEPARATOR + PlaceTexts.distance(meters)

        WrongWay -> context.getString(R.string.watch_turn_around)

        is OffRoute -> context.getString(R.string.watch_off_route) + SEPARATOR + PlaceTexts.distance(meters)

        is Daylight -> daylightText(context, daylight)

        is Near -> point.title(context)

        is NextTurn ->
            listOf(PlaceTexts.distance(state.metersToTurn), state.nextStreet)
                .filter(String::isNotEmpty)
                .joinToString(SEPARATOR)
    }

    private companion object {
        const val SEPARATOR = " • "
    }
}
