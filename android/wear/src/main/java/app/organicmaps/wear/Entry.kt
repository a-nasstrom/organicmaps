package app.organicmaps.wear

import android.content.Context
import android.content.Intent
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.WorkoutKind

/**
 * What the app is opened to do from outside of it, by a tile or the watch face: no more than its own buttons do, as any
 * app may send it.
 */
internal enum class Entry {
    WALK,
    RIDE,

    /** A recording of the kind last chosen, as by the watch's extra button. */
    RECORD,
    MAP,
    ;

    /** The kind is the user's choice, as in the recording menu: [RECORD] takes it next. */
    val isChoice: Boolean get() = this == WALK || this == RIDE

    fun intent(context: Context): Intent = Intent(context, MapActivity::class.java).putExtra(EXTRA, name)

    /** What to record, null for nothing: an outing, one to recover too, and a countdown are only seen. */
    fun kind(navigator: Navigator): WorkoutKind? = when {
        navigator.workout.isRunning || navigator.countdown.isRunning -> null
        this == WALK -> WorkoutKind.WALK
        this == RIDE -> WorkoutKind.RIDE
        this == RECORD -> navigator.startKind
        else -> null
    }

    companion object {
        const val EXTRA = "open"

        /** Null when there is none, or it is done already: the recent apps repeat the intent a task began with. */
        fun of(intent: Intent): Entry? {
            if (intent.flags and Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY != 0) return null
            // The phone's link (WearNavigationData.mapLink) opens the map only.
            if (intent.action == Intent.ACTION_VIEW) return null
            val name = intent.getStringExtra(EXTRA)
            return entries.find { it.name == name }
        }
    }
}
