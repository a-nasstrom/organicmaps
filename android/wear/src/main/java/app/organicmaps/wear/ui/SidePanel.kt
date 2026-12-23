package app.organicmaps.wear.ui

import app.organicmaps.wear.core.SidePanelNative
import app.organicmaps.wear.core.SidePanelNative.Input
import app.organicmaps.wear.core.SidePanelNative.Panel
import app.organicmaps.wear.route.Metric
import app.organicmaps.wear.route.WorkoutKind

/** What the side panel is told of the outing (wearable::screen::SidePanelInput); null for what is not known. */
internal data class SidePanelInput(
    val kind: WorkoutKind,
    /** The screen, dp. */
    val width: Double,
    val height: Double,
    val isRound: Boolean,
    val accentMode: AccentMode = AccentMode.BY_SCREEN,
    val heartRate: Double? = null,
    val metersDone: Double? = null,
    val ascent: Double? = null,
    /** Meters per second. */
    val speed: Double? = null,
    /** No position for a while, or a pause that may be the GPS's. */
    val isPositionLost: Boolean = false,
    val isPausedByUser: Boolean = false,
    val isAutoPaused: Boolean = false,
    /** Measured on this watch: not so along the phone's route alone. */
    val isRecording: Boolean = true,
    /** The route followed, the watch's or the phone's. */
    val route: Route? = null,
) {
    /** Whether the accent line shows; for the screenshots also whatever the screen. */
    enum class AccentMode { BY_SCREEN, ALWAYS, NEVER }

    data class Route(
        val metersToTurn: Double? = null,
        /** Near the turn, or just told (NavigationState.isTurnPanelDue). */
        val isTurnDue: Boolean = false,
        val isOffRoute: Boolean = false,
        val isWrongWay: Boolean = false,
        val isOnApproach: Boolean = false,
        val metersLeft: Double? = null,
        val ascentLeft: Double? = null,
        /** From now, with the rests. */
        val arrivalSeconds: Double? = null,
        val completion: Double? = null,
    )

    /** For SidePanelNative.nativePanel. */
    fun write(): DoubleArray {
        val values = DoubleArray(Input.SIZE)
        values[Input.KIND] = kind.code.toDouble()
        values[Input.WIDTH] = width
        values[Input.HEIGHT] = height
        values[Input.IS_ROUND] = number(isRound)
        values[Input.ACCENT_MODE] = accentMode.ordinal.toDouble()
        values[Input.HEART_RATE] = number(heartRate)
        values[Input.METERS_DONE] = number(metersDone)
        values[Input.ASCENT] = number(ascent)
        values[Input.SPEED] = number(speed)
        values[Input.IS_POSITION_LOST] = number(isPositionLost)
        values[Input.IS_PAUSED_BY_USER] = number(isPausedByUser)
        values[Input.IS_AUTO_PAUSED] = number(isAutoPaused)
        values[Input.IS_RECORDING] = number(isRecording)
        values[Input.HAS_ROUTE] = number(route != null)
        val way = route ?: Route()
        values[Input.METERS_TO_TURN] = number(way.metersToTurn)
        values[Input.IS_TURN_DUE] = number(way.isTurnDue)
        values[Input.IS_OFF_ROUTE] = number(way.isOffRoute)
        values[Input.IS_WRONG_WAY] = number(way.isWrongWay)
        values[Input.IS_ON_APPROACH] = number(way.isOnApproach)
        values[Input.METERS_LEFT] = number(way.metersLeft)
        values[Input.ASCENT_LEFT] = number(way.ascentLeft)
        values[Input.ARRIVAL_SECONDS] = number(way.arrivalSeconds)
        values[Input.COMPLETION] = number(way.completion)
        return values
    }

    private fun number(value: Boolean) = if (value) 1.0 else 0.0

    private fun number(value: Double?) = value ?: Double.NaN
}

/**
 * The panel beside the map during an outing, from the top down: what it shows is the core's choice, one for both
 * watches (wearable::screen::SidePanel); the values in meters, m/s, seconds, beats per minute.
 */
internal data class SidePanel(
    /** Not of now: its sign in the heart rate's place. */
    val state: State,
    val heartRate: Double?,
    val turn: Turn?,
    /** The large number: a dash without its value, never another one. */
    val main: Field,
    /** Paused: the large number stands still. */
    val isMainDimmed: Boolean,
    /** Its value always known. */
    val accent: Field?,
    /** The distance left is to the route's start. */
    val isToStart: Boolean,
    /** Along the route, from 0 to 1; null without a route. */
    val progress: Double?,
    /** Of the screen's width. */
    val share: Double,
) {
    /** Whether the numbers are of now. */
    enum class State { CURRENT, POSITION_LOST, PAUSED, AUTO_PAUSED }

    data class Turn(val meters: Double, val isEmphasised: Boolean)

    data class Field(val metric: Metric, val value: Double?)

    companion object {
        fun of(input: SidePanelInput): SidePanel = read(SidePanelNative.nativePanel(input.write()))

        /** The answer of SidePanelNative.nativePanel. */
        fun read(values: DoubleArray): SidePanel {
            fun known(index: Int) = values[index].takeIf { !it.isNaN() }

            fun metric(index: Int) = known(index)?.let { Metric.entries[it.toInt()] }
            return SidePanel(
                state = State.entries[values[Panel.STATE].toInt()],
                heartRate = known(Panel.HEART_RATE),
                turn = known(Panel.TURN_METERS)?.let { Turn(it, values[Panel.IS_TURN_EMPHASISED] != 0.0) },
                main = Field(Metric.entries[values[Panel.MAIN_METRIC].toInt()], known(Panel.MAIN_VALUE)),
                isMainDimmed = values[Panel.IS_MAIN_DIMMED] != 0.0,
                accent = metric(Panel.ACCENT_METRIC)?.let { Field(it, known(Panel.ACCENT_VALUE)) },
                isToStart = values[Panel.IS_TO_START] != 0.0,
                progress = known(Panel.PROGRESS),
                share = values[Panel.SHARE],
            )
        }
    }
}

/** What is told for a while beside the panel (wearable::screen::Notice), the most important first. */
internal enum class PanelNotice {
    NONE,
    ROUTE_NOT_RESTORED,
    REROUTING,
    POSITION_LOST,
    WRONG_WAY,
    OFF_ROUTE,
    ROUTE_START,
    STOP_REACHED,
    LAP,
    DAYLIGHT,
    PLACE_AHEAD,
    ;

    companion object {
        /** The one to tell of those that wait, with the panel's [turn]. */
        fun of(waiting: Collection<PanelNotice>, turn: SidePanel.Turn?): PanelNotice {
            val numbers = waiting.map { it.ordinal }.toIntArray()
            val number =
                SidePanelNative.nativeNotice(numbers, turn?.meters ?: Double.NaN, turn?.isEmphasised == true)
            return entries[number]
        }
    }
}
