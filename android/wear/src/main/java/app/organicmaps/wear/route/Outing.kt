package app.organicmaps.wear.route

import android.content.Context
import app.organicmaps.wear.R
import app.organicmaps.wear.ui.turnText

/** What goes on, as it is told outside of the app: by the ongoing activity, the tile and the watch face. */
internal sealed interface Outing {
    /**
     * Nothing, a direction to a point, a route not started and the countdown too; a workout the killed app left till
     * the user continues it.
     */
    data object None : Outing

    data class Recording(val type: RouteType, val meters: Double, val seconds: Double, val standing: Standing?) :
        Outing

    /** The [step] and the [state] are null before the first position. */
    data class Route(
        val type: RouteType,
        /** The finish's, a round trip's title; empty for a place without one. */
        val name: String,
        val step: GuidanceStep?,
        val state: NavigationState?,
        val arrivalSeconds: Double,
        val standing: Standing?,
    ) : Outing

    companion object {
        fun of(navigator: Navigator): Outing {
            val workout = navigator.workout
            val standing = Standing.of(workout)
            return when {
                navigator.recovered != null -> None

                navigator.phase == Navigator.Phase.NAVIGATING -> {
                    val guide = navigator.guide
                    // A pause not settled: the turn stays, as on the dimmed screen, till the position is lost for sure.
                    val told = standing.takeIf { !workout.isPauseProvisional || workout.isPositionLost }
                    Route(
                        navigator.type,
                        navigator.finishName,
                        guide.step(),
                        guide.state,
                        navigator.arrivalSeconds,
                        told,
                    )
                }

                workout.isRunning ->
                    Recording(workout.type, workout.values.meters, workout.seconds, standing)

                else -> None
            }
        }
    }
}

/** Why the outing's numbers stand. */
internal enum class Standing(val icon: Int, val text: Int) {
    NO_POSITION(R.drawable.ic_location_off, R.string.watch_waiting_for_gps),
    AUTO_PAUSED(R.drawable.ic_pause_auto, R.string.watch_auto_pause),
    PAUSED(R.drawable.ic_pause, R.string.watch_paused),
    ;

    companion object {
        /** No position for a while, or its first seconds (a pause not settled), is not the user's stop (S7). */
        fun of(workout: Workout): Standing? = when {
            workout.isPositionLost || workout.isPauseProvisional -> NO_POSITION
            !workout.isPaused -> null
            workout.pause == Workout.WorkoutPause.BY_USER -> PAUSED
            else -> AUTO_PAUSED
        }
    }
}

/** A sign and its words where the updates come late: without meters, which would not be true any more. */
internal data class OutingSign(val icon: Int, val words: String)

/**
 * The next turn with its street, or in words without one, or the state in its place. An auto-pause leaves the turn: at
 * each traffic light it would hide it. What is told for a few seconds of a place ahead or the sunset is left out.
 */
internal fun Outing.Route.sign(
    context: Context,
    turnWords: (NavigationState) -> String = { turnText(context, it) },
): OutingSign? {
    if (standing != null && standing != Standing.AUTO_PAUSED) {
        return OutingSign(standing.icon, context.getString(standing.text))
    }
    val isBrief = step is GuidanceStep.Near || step is GuidanceStep.Daylight
    val told = (if (isBrief) state?.let(GuidanceStep::NextTurn) else step) ?: return null
    val words =
        when (told) {
            is GuidanceStep.NextTurn -> told.state.nextStreet.ifEmpty { turnWords(told.state) }
            is GuidanceStep.StopMissed -> context.getString(R.string.watch_skip_stop, told.letter)
            is GuidanceStep.OffRoute -> context.getString(R.string.watch_off_route)
            else -> told.text(context)
        }
    return OutingSign(told.icon, words)
}
