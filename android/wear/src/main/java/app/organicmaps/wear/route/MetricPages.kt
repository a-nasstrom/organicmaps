package app.organicmaps.wear.route

import android.content.Context
import app.organicmaps.wear.R
import app.organicmaps.wear.core.MetricsNative

/** What a field of the workout shows (wearable::Metric, in its order); the color of its title. */
internal enum class Metric(val title: Int, val tone: Tone = Tone.WAY) {
    ELAPSED_TIME(R.string.watch_elapsed_time, Tone.TIME),
    DISTANCE(R.string.placepage_distance, Tone.DISTANCE),
    CURRENT_PACE(R.string.watch_pace, Tone.SPEED),
    AVERAGE_PACE(R.string.watch_average_pace, Tone.SPEED),
    CURRENT_SPEED(R.string.watch_speed, Tone.SPEED),
    AVERAGE_SPEED(R.string.watch_average_speed, Tone.SPEED),
    HEART_RATE(R.string.watch_heart_rate, Tone.HEART),
    HEART_RATE_ZONE(R.string.watch_heart_rate_zone, Tone.HEART),
    ASCENT(R.string.elevation_profile_ascent, Tone.HEIGHT),
    ALTITUDE(R.string.watch_elevation, Tone.HEIGHT),

    // With the rest, as Health Services counts them: not the active energy of the watchOS app.
    ENERGY(R.string.watch_calories, Tone.ENERGY),
    STEPS(R.string.watch_steps, Tone.HEIGHT),
    REMAINING_DISTANCE(R.string.watch_distance_left),
    REMAINING_TIME(R.string.watch_time_left),
    ARRIVAL(R.string.watch_arrival),
    CLOCK_TIME(R.string.watch_time_now),
    TIME_TO_SUNSET(R.string.watch_time_to_sunset, Tone.HEIGHT),

    // The climb left on the route: of the side panel, not offered here.
    REMAINING_ASCENT(R.string.elevation_profile_ascent, Tone.HEIGHT),
    ;

    enum class Tone { WAY, TIME, DISTANCE, SPEED, HEART, HEIGHT, ENERGY }
}

/** The fields shown for each kind of workout, navigating or not, as the user set them. */
internal class MetricPages(context: Context) {
    private val prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)

    /** In their order, the first four at a glance. */
    fun fields(kind: WorkoutKind, isNavigating: Boolean): List<Metric> = read(text(kind, isNavigating)).flatten()

    /** What the field may become: not what is shown already. */
    fun choices(metric: Metric, kind: WorkoutKind, isNavigating: Boolean): List<Metric> {
        val shown = fields(kind, isNavigating)
        return MetricsNative
            .nativeChoices(kind.code, isNavigating)
            .map { Metric.entries[it] }
            .filter { it == metric || it !in shown }
    }

    fun replace(old: Metric, new: Metric, kind: WorkoutKind, isNavigating: Boolean) {
        val pages = read(text(kind, isNavigating)).map { page -> page.map { if (it == old) new else it } }
        prefs.edit().putString(key(kind, isNavigating), write(pages)).apply()
    }

    private fun text(kind: WorkoutKind, isNavigating: Boolean): String {
        val kept = prefs.getString(key(kind, isNavigating), null).orEmpty()
        return MetricsNative.nativePages(kept, kind.code, isNavigating)
    }

    companion object {
        private const val PREFS = "metrics"

        private fun key(kind: WorkoutKind, isNavigating: Boolean) = "${kind.name}.$isNavigating"

        fun read(text: String): List<List<Metric>> =
            text.split(';').map { page -> page.split(',').mapNotNull { Metric.entries.getOrNull(it.toInt()) } }

        fun write(pages: List<List<Metric>>): String =
            pages.joinToString(";") { page -> page.joinToString(",") { it.ordinal.toString() } }
    }
}
