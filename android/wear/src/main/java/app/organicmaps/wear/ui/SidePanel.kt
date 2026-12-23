package app.organicmaps.wear.ui

import app.organicmaps.wear.core.SidePanelNative
import app.organicmaps.wear.core.SidePanelNative.Input
import app.organicmaps.wear.core.SidePanelNative.Panel
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.route.Metric
import app.organicmaps.wear.route.NavigationState
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.RouteType
import app.organicmaps.wear.route.Turn
import app.organicmaps.wear.route.Workout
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
    /** Meters per second, over the moving time. */
    val averageSpeed: Double? = null,
    /** No position for a while, or a pause that may be the GPS's. */
    val isPositionLost: Boolean = false,
    val isPausedByUser: Boolean = false,
    val isAutoPaused: Boolean = false,
    /** Measured on this watch: not so along the phone's route alone. */
    val isRecording: Boolean = true,
    /** The route followed, the watch's or the phone's. */
    val route: Route? = null,
) {
    /** Whether both lines under the large number show; for the screenshots also whatever the screen. */
    enum class AccentMode { BY_SCREEN, ALWAYS, NEVER }

    data class Route(
        val metersToTurn: Double? = null,
        val isTurnFinish: Boolean = false,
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
        values[Input.AVERAGE_SPEED] = number(averageSpeed)
        values[Input.IS_POSITION_LOST] = number(isPositionLost)
        values[Input.IS_PAUSED_BY_USER] = number(isPausedByUser)
        values[Input.IS_AUTO_PAUSED] = number(isAutoPaused)
        values[Input.IS_RECORDING] = number(isRecording)
        values[Input.HAS_ROUTE] = number(route != null)
        val way = route ?: Route()
        values[Input.METERS_TO_TURN] = number(way.metersToTurn)
        values[Input.IS_TURN_FINISH] = number(way.isTurnFinish)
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
 * An outing is shown: a workout, a navigation, or the phone's while its route is on the map; the panel is beside the
 * map. Not while a route is planned or a trail previewed on the way: their bars are along the rim.
 */
internal val AppState.showsSidePanel: Boolean
    get() {
        val isOuting = navigator.workout.isRunning || isPhoneGuiding
        return when (navigator.phase) {
            Navigator.Phase.NAVIGATING -> true
            Navigator.Phase.IDLE -> isOuting && trails.preview == null && navigator.wantedPoint == null
            Navigator.Phase.BUILDING -> navigator.workout.isRunning || (navigator.isStartingAtOnce && isPhoneGuiding)
            Navigator.Phase.PREVIEW -> false
        }
    }

/** The guidance whose turn is shown: the watch's, else the phone's. */
internal val AppState.shownTurn: NavigationState?
    get() = if (navigator.phase == Navigator.Phase.NAVIGATING) navigator.guide.state else phoneTurn

/** The outing's numbers are of the last position known; a recovered route waits for one too. */
internal val AppState.waitsForPosition: Boolean
    get() = with(navigator) {
        workout.isRunning && (workout.isPositionLost || workout.isPauseProvisional || isWaitingToResume)
    }

/** The outing now, on a screen of the size in dp. */
internal fun AppState.sidePanelInput(width: Double, height: Double, isRound: Boolean): SidePanelInput {
    val workout = navigator.workout
    val isRunning = workout.isRunning
    val values = workout.values.takeIf { isRunning }
    return SidePanelInput(
        kind = if (isRunning) workout.kind else WorkoutKind.of(phoneRoute.type),
        width = width,
        height = height,
        isRound = isRound,
        accentMode = accentMode,
        heartRate = workout.readings.heartRate.takeIf { isRunning },
        metersDone = values?.meters,
        ascent = values?.ascent,
        averageSpeed = values?.averageSpeed,
        isPositionLost = waitsForPosition,
        isPausedByUser = workout.pause == Workout.WorkoutPause.BY_USER,
        isAutoPaused = workout.pause == Workout.WorkoutPause.BY_ITSELF,
        isRecording = isRunning,
        route =
            when {
                navigator.phase == Navigator.Phase.NAVIGATING -> ownRoute()
                isPhoneGuiding -> followedPhoneRoute()
                else -> null
            },
    )
}

private fun AppState.ownRoute(): SidePanelInput.Route {
    val now = navigator.guide.state ?: return SidePanelInput.Route()
    return SidePanelInput.Route(
        metersToTurn = now.metersToTurn.takeIf { now.onRoute },
        isTurnFinish = now.turn == Turn.DESTINATION,
        isTurnDue = now.isTurnPanelDue,
        isOffRoute = now.isOffRoute,
        isWrongWay = now.isWrongWay,
        isOnApproach = now.isOnApproach,
        metersLeft = now.metersLeft,
        ascentLeft = navigator.route?.elevation?.ascentLeft(now.routeMetersLeft),
        arrivalSeconds = navigator.arrivalSeconds,
        completion = now.completion,
    )
}

private fun AppState.followedPhoneRoute(): SidePanelInput.Route {
    val details = phoneRoute.details ?: return SidePanelInput.Route()
    return SidePanelInput.Route(
        metersToTurn = details.metersToTurn,
        isTurnFinish = phoneTurn?.turn == Turn.DESTINATION,
        // By the phone's way of travel, as on watchOS: the phone tells no moment its voice spoke.
        isTurnDue =
            details.metersToTurn?.let {
                WearMapNative.nativeIsTurnPanelDue(it, phoneRoute.type == RouteType.BICYCLE, NOT_TOLD)
            } == true,
        metersLeft = details.metersLeft,
        arrivalSeconds = details.remainingTimeSeconds?.toDouble(),
        completion = details.completion,
    )
}

// The phone tells no moment its voice spoke: its turn is close by the distance only.
private const val NOT_TOLD = -1.0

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
    /** Under it, from the top down: two at most, their values always known. */
    val lines: List<Field>,
    /** The distance left is to the route's start. */
    val isToStart: Boolean,
    /** Along the route, from 0 to 1; null without a route. */
    val progress: Double?,
    /** Of the screen's width. */
    val share: Double,
) {
    /** Whether the numbers are of now. */
    enum class State { CURRENT, POSITION_LOST, PAUSED, AUTO_PAUSED }

    data class Turn(
        val meters: Double,
        val isEmphasised: Boolean,
        /** Not at the finish while the large number is the same distance: the sign alone. */
        val isDistanceShown: Boolean = true,
    )

    data class Field(val metric: Metric, val value: Double?)

    companion object {
        fun of(input: SidePanelInput): SidePanel = read(SidePanelNative.nativePanel(input.write()))

        /** The answer of SidePanelNative.nativePanel. */
        fun read(values: DoubleArray): SidePanel {
            fun known(index: Int) = values[index].takeIf { !it.isNaN() }

            fun line(metric: Int, value: Int) = known(metric)?.let { Field(Metric.entries[it.toInt()], known(value)) }
            return SidePanel(
                state = State.entries[values[Panel.STATE].toInt()],
                heartRate = known(Panel.HEART_RATE),
                turn =
                    known(Panel.TURN_METERS)?.let {
                        Turn(
                            meters = it,
                            isEmphasised = values[Panel.IS_TURN_EMPHASISED] != 0.0,
                            isDistanceShown = values[Panel.IS_TURN_DISTANCE_SHOWN] != 0.0,
                        )
                    },
                main = Field(Metric.entries[values[Panel.MAIN_METRIC].toInt()], known(Panel.MAIN_VALUE)),
                isMainDimmed = values[Panel.IS_MAIN_DIMMED] != 0.0,
                lines =
                    listOfNotNull(
                        line(Panel.LINE_METRIC, Panel.LINE_VALUE),
                        line(Panel.SECOND_LINE_METRIC, Panel.SECOND_LINE_VALUE),
                    ),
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
