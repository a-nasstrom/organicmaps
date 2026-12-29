package app.organicmaps.wear.core

import app.organicmaps.wear.route.Metric
import app.organicmaps.wear.ui.MinimalPanel
import app.organicmaps.wear.ui.PanelForm
import app.organicmaps.wear.ui.PanelNotice
import app.organicmaps.wear.ui.PanelShow
import app.organicmaps.wear.ui.ScreenLists
import app.organicmaps.wear.ui.SidePanel

/**
 * What an outing shows beside the map (wearable/side_panel.hpp) and its cards (wearable::screen::GetCards), for
 * [SidePanel], [PanelNotice] and [ScreenLists]. Unknown values are NaN both ways.
 */
internal object SidePanelNative {
    /** The layout of [nativePanel]'s input. */
    object Input {
        const val IS_ROUND = 0
        const val HEART_RATE = 1
        const val MAX_HEART_RATE = 2
        const val METERS_DONE = 3
        const val ASCENT = 4
        const val AVERAGE_SPEED = 5
        const val IS_POSITION_LOST = 6
        const val IS_PAUSE_PROVISIONAL = 7
        const val IS_WAITING_TO_RESUME = 8
        const val IS_PAUSED_BY_USER = 9
        const val IS_AUTO_PAUSED = 10
        const val IS_RECORDING = 11
        const val HAS_ROUTE = 12
        const val METERS_TO_TURN = 13
        const val IS_TURN_FINISH = 14
        const val IS_TURN_DUE = 15
        const val IS_OFF_ROUTE = 16
        const val IS_WRONG_WAY = 17
        const val IS_ON_APPROACH = 18
        const val METERS_LEFT = 19
        const val ASCENT_LEFT = 20
        const val ARRIVAL_SECONDS = 21
        const val COMPLETION = 22
        const val METERS_TO_ROUTE = 23
        const val SIZE = 24
    }

    /** The layout of [nativePanel]'s answer. */
    object Panel {
        const val STATE = 0
        const val HEART_RATE = 1
        const val HEART_ZONE = 2
        const val IS_POSITION_LOST_TOLD = 3
        const val TURN_METERS = 4
        const val IS_TURN_EMPHASISED = 5
        const val IS_TURN_DISTANCE_SHOWN = 6
        const val MAIN_METRIC = 7
        const val MAIN_VALUE = 8
        const val LINE_METRIC = 9
        const val LINE_VALUE = 10
        const val SECOND_LINE_METRIC = 11
        const val SECOND_LINE_VALUE = 12
        const val IS_TO_START = 13
        const val PROGRESS = 14
        const val SHARE = 15
        const val METERS_TO_ROUTE = 16
        const val SIZE = 17
    }

    /** The layout of [nativeMinimalPanel]'s answer. */
    object Minimal {
        const val STATE = 0
        const val MAIN_METRIC = 1
        const val MAIN_VALUE = 2
        const val TURN_METERS = 3
        const val IS_TURN_DISTANCE_SHOWN = 4
        const val PROGRESS = 5
        const val SHARE = 6
        const val IS_SIGN_ALONE = 7
        const val METERS_TO_ROUTE = 8
        const val SIZE = 9
    }

    init {
        System.loadLibrary("organicmaps_wear")
        // The enums and the layouts follow the core's by number: one changed on one side only fails here, at once.
        val sizes = nativeSizes().toList()
        val own =
            listOf(
                ScreenLists.Card.entries.size,
                PanelNotice.entries.size,
                SidePanel.State.entries.size,
                Metric.entries.size,
                Input.SIZE,
                Panel.SIZE,
                PanelForm.entries.size,
                MinimalPanel.State.entries.size,
                Minimal.SIZE,
            )
        check(sizes == own) { "The side panel's enums and layouts differ from the core's: $own, not $sizes" }
    }

    @JvmStatic
    private external fun nativeSizes(): IntArray

    /** wearable::screen::GetPanelShow, as [PanelShow]; [phase] is a Navigator.Phase. */
    @JvmStatic
    external fun nativePanelShow(
        phase: Int,
        isStartingAtOnce: Boolean,
        isRecording: Boolean,
        isPhoneGuiding: Boolean,
        hasCard: Boolean,
    ): Int

    /** wearable::screen::GetSidePanel, by [Input] and [Panel]. */
    @JvmStatic
    external fun nativePanel(input: DoubleArray): DoubleArray

    /** wearable::screen::GetSpeedText in the units of the settings: the number, without its unit. */
    @JvmStatic
    external fun nativeSpeedText(metersPerSecond: Double): String

    /** wearable::screen::GetArrivalText. */
    @JvmStatic
    external fun nativeArrivalText(arrivalSeconds: Long, utcOffsetSeconds: Int, is24Hours: Boolean): String

    /**
     * The turn as the voice says it (wearable::VoiceNotices::GetDirectionText) in a locale of its words; `turn` is
     * [app.organicmaps.wear.route.Turn]'s ordinal, routing::turns::CarDirection.
     */
    @JvmStatic
    external fun nativeTurnText(locale: String, turn: Int, roundaboutExit: Int): String

    /**
     * wearable::screen::GetCards of a session (SessionNative's), 0 before there is one, by the setting of the way back
     * (SessionNative.BACK_SETTING_*): by two, a [ScreenLists.Card] and 1 when it is enabled.
     */
    @JvmStatic
    external fun nativeCards(session: Long, backSetting: Int, countsLaps: Boolean): IntArray

    /**
     * wearable::screen::GetNotice, as [PanelNotice]; the panel's turn, NaN without one; [isStopAsked]: the card asks
     * whether to skip a stop.
     */
    @JvmStatic
    external fun nativeNotice(
        waiting: IntArray,
        metersToTurn: Double,
        isTurnEmphasised: Boolean,
        isStopAsked: Boolean,
    ): Int

    /** wearable::screen::GetMinimalPanel, by [Input] and [Minimal]. */
    @JvmStatic
    external fun nativeMinimalPanel(input: DoubleArray, isRerouting: Boolean): DoubleArray

    /** wearable::screen::GetMinimalColor of a View and a [MinimalPanel.State], 0xAARRGGBB; 0 in the usual state. */
    @JvmStatic
    external fun nativeMinimalColor(view: Int, state: Int): Int
}
