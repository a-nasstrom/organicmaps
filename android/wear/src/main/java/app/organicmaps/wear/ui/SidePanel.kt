package app.organicmaps.wear.ui

import app.organicmaps.wear.core.SidePanelNative
import app.organicmaps.wear.core.SidePanelNative.Input
import app.organicmaps.wear.core.SidePanelNative.Minimal
import app.organicmaps.wear.core.SidePanelNative.Panel
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.route.Metric
import app.organicmaps.wear.route.NavigationState
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.RouteType
import app.organicmaps.wear.route.Turn
import app.organicmaps.wear.route.Workout
import app.organicmaps.wear.route.wantedPoint

/** What the side panel is told of the outing (wearable::screen::SidePanelInput); null for what is not known. */
internal data class SidePanelInput(
    val isRound: Boolean,
    val heartRate: Double? = null,
    /** What the zones count from; null when not known. */
    val maxHeartRate: Double? = null,
    val metersDone: Double? = null,
    val ascent: Double? = null,
    /** Meters per second, over the moving time. */
    val averageSpeed: Double? = null,
    /** No position for a while. */
    val isPositionLost: Boolean = false,
    /** A pause that may be the GPS's. */
    val isPauseProvisional: Boolean = false,
    /** A recovered route waits for the first position. */
    val isWaitingToResume: Boolean = false,
    val isPausedByUser: Boolean = false,
    val isAutoPaused: Boolean = false,
    /** Measured on this watch: not so along the phone's route alone. */
    val isRecording: Boolean = true,
    /** The route followed, the watch's or the phone's. */
    val route: Route? = null,
) {
    data class Route(
        val metersToTurn: Double? = null,
        val isTurnFinish: Boolean = false,
        /** Near the turn, or just told (NavigationState.isTurnPanelDue). */
        val isTurnDue: Boolean = false,
        val isOffRoute: Boolean = false,
        /** How far it is, from the first position off it; null on it (NavigationState.metersToRoute). */
        val metersToRoute: Double? = null,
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
        values[Input.IS_ROUND] = number(isRound)
        values[Input.HEART_RATE] = number(heartRate)
        values[Input.MAX_HEART_RATE] = number(maxHeartRate)
        values[Input.METERS_DONE] = number(metersDone)
        values[Input.ASCENT] = number(ascent)
        values[Input.AVERAGE_SPEED] = number(averageSpeed)
        values[Input.IS_POSITION_LOST] = number(isPositionLost)
        values[Input.IS_PAUSE_PROVISIONAL] = number(isPauseProvisional)
        values[Input.IS_WAITING_TO_RESUME] = number(isWaitingToResume)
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
        values[Input.METERS_TO_ROUTE] = number(way.metersToRoute)
        return values
    }

    private fun number(value: Boolean) = if (value) 1.0 else 0.0

    private fun number(value: Double?) = value ?: Double.NaN
}

/** The panel beside the map (wearable::screen::PanelShow). */
internal enum class PanelShow { HIDDEN, WHOLE, MARK }

/** Whether the panel is beside the map, and what is looked at puts in its place: the core's choice. */
internal val AppState.panelShow: PanelShow
    get() =
        with(navigator) {
            // The place's card, a route's being built, the question of a stop and the one without maps are beside the
            // usual panel, but over the map with the mark.
            val card = openCard
            val isBesideUsual =
                when (card) {
                    null -> showsPlaceCard
                    is OpenCard.Step -> card.step == RouteStep.Building
                    else -> card == OpenCard.NoMaps || card is OpenCard.MissedStop
                }
            val hasCard = if (isBesideUsual) settings.panelForm == PanelForm.MINIMAL else card != null
            val show =
                SidePanelNative.nativePanelShow(
                    phase.ordinal,
                    isStartingAtOnce,
                    workout.isRunning,
                    isPhoneGuiding,
                    hasCard,
                )
            PanelShow.entries[show]
        }

/** A route followed or a recording without one being planned (AppModel.isOnOuting). */
internal val Navigator.isOnOuting: Boolean
    get() = isOnOuting(phase, workout.isRunning)

/** The core's rule: during an outing a point is chosen from the menu only. */
internal val AppState.mayMapTapOpenCard: Boolean
    get() = WearMapNative.nativeMayMapTapOpenCard(navigator.isOnOuting)

internal fun isOnOuting(phase: Navigator.Phase, isRecording: Boolean): Boolean =
    phase == Navigator.Phase.NAVIGATING || (phase == Navigator.Phase.IDLE && isRecording)

/** The guidance whose turn is shown: the watch's, else the phone's. */
internal val AppState.shownTurn: NavigationState?
    get() = if (navigator.phase == Navigator.Phase.NAVIGATING) navigator.guide.state else phoneTurn

/** The outing now. */
internal fun AppState.sidePanelInput(isRound: Boolean): SidePanelInput {
    val workout = navigator.workout
    val isRunning = workout.isRunning
    val values = workout.values.takeIf { isRunning }
    return SidePanelInput(
        isRound = isRound,
        heartRate = workout.readings.heartRate.takeIf { isRunning },
        maxHeartRate = settings.maxHeartRate.takeIf { it > 0 }?.toDouble(),
        metersDone = values?.meters,
        ascent = values?.ascent,
        averageSpeed = values?.averageSpeed,
        isPositionLost = isRunning && workout.isPositionLost,
        isPauseProvisional = isRunning && workout.isPauseProvisional,
        isWaitingToResume = isRunning && navigator.recovery.isWaiting,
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
        metersToRoute = now.metersToRoute,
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
    /** Not of now: its sign in the heart rate's place, and the large number dimmed. */
    val state: State,
    val heartRate: Double?,
    /** 1 to 5, 0 below the first; null with no maximum known. */
    val heartZone: Int?,
    /** PanelNotice.POSITION_LOST waits to be told. */
    val isPositionLostTold: Boolean,
    val turn: Turn?,
    /** Off the route, in the turn's place: how far it is. */
    val metersToRoute: Double?,
    /** The large number: a dash without its value, never another one. */
    val main: Field,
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
                heartZone = known(Panel.HEART_ZONE)?.toInt(),
                isPositionLostTold = values[Panel.IS_POSITION_LOST_TOLD] != 0.0,
                turn =
                    known(Panel.TURN_METERS)?.let {
                        Turn(
                            meters = it,
                            isEmphasised = values[Panel.IS_TURN_EMPHASISED] != 0.0,
                            isDistanceShown = values[Panel.IS_TURN_DISTANCE_SHOWN] != 0.0,
                        )
                    },
                metersToRoute = known(Panel.METERS_TO_ROUTE),
                main = Field(Metric.entries[values[Panel.MAIN_METRIC].toInt()], known(Panel.MAIN_VALUE)),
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
    POINT_REACHED,
    ON_TRAIL,
    LAP,
    MARK,
    DAYLIGHT,
    PLACE_AHEAD,
    ;

    companion object {
        /** The one to tell of those that wait, with the panel's [turn]; [isStopAsked]: the card asks about a stop. */
        fun of(waiting: Collection<PanelNotice>, turn: SidePanel.Turn?, isStopAsked: Boolean): PanelNotice {
            val numbers = waiting.map { it.ordinal }.toIntArray()
            val meters = turn?.meters ?: Double.NaN
            val number = SidePanelNative.nativeNotice(numbers, meters, turn?.isEmphasised == true, isStopAsked)
            return entries[number]
        }
    }
}

/** How much of the panel there is, the user's setting (wearable::screen::PanelForm). */
internal enum class PanelForm { USUAL, MINIMAL }

/**
 * The small mark over the map in the panel's place (wearable::screen::MinimalPanel): one number, or the turn as it
 * comes near. The notices stay the usual panel's: [PanelNotice.of] is asked with the turn of [SidePanel].
 */
internal data class MinimalPanel(
    /** What its color and its sign tell. */
    val state: State,
    /** The state's sign in place of the number and the turn; else it is over the number, or beside the turn. */
    val isSignAlone: Boolean,
    /** Off the route, in the number's place under the state's sign: how far it is; null when not known. */
    val metersToRoute: Double?,
    val main: SidePanel.Field,
    /** In the number's place while it is there. */
    val turn: SidePanel.Turn?,
    /** Along the route, from 0 to 1, for the rim; null without a route. */
    val progress: Double?,
    /** Of the screen's width, taken from the map: none. */
    val share: Double,
) {
    enum class State { USUAL, REROUTING, POSITION_LOST, WRONG_WAY, OFF_ROUTE, PAUSED, AUTO_PAUSED }

    companion object {
        /** [isRerouting]: [PanelNotice.REROUTING] waits to be told. */
        fun of(input: SidePanelInput, isRerouting: Boolean): MinimalPanel =
            read(SidePanelNative.nativeMinimalPanel(input.write(), isRerouting))

        /** The answer of SidePanelNative.nativeMinimalPanel. */
        fun read(values: DoubleArray): MinimalPanel {
            fun known(index: Int) = values[index].takeIf { !it.isNaN() }
            return MinimalPanel(
                state = State.entries[values[Minimal.STATE].toInt()],
                isSignAlone = values[Minimal.IS_SIGN_ALONE] != 0.0,
                metersToRoute = known(Minimal.METERS_TO_ROUTE),
                main = SidePanel.Field(Metric.entries[values[Minimal.MAIN_METRIC].toInt()], known(Minimal.MAIN_VALUE)),
                turn =
                    known(Minimal.TURN_METERS)?.let {
                        SidePanel.Turn(it, true, values[Minimal.IS_TURN_DISTANCE_SHOWN] != 0.0)
                    },
                progress = known(Minimal.PROGRESS),
                share = values[Minimal.SHARE],
            )
        }
    }
}
