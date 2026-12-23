package app.organicmaps.wear.core

import app.organicmaps.wear.route.Metric
import app.organicmaps.wear.ui.PanelNotice
import app.organicmaps.wear.ui.ScreenLists
import app.organicmaps.wear.ui.SidePanel
import app.organicmaps.wear.ui.SidePanelInput

/**
 * What an outing shows beside the map (wearable/side_panel.hpp) and its cards (wearable::screen::GetCards), for
 * [SidePanel], [PanelNotice] and [ScreenLists]. Unknown values are NaN both ways.
 */
internal object SidePanelNative {
    /** The layout of [nativePanel]'s input. */
    object Input {
        const val KIND = 0
        const val WIDTH = 1
        const val HEIGHT = 2
        const val IS_ROUND = 3
        const val ACCENT_MODE = 4
        const val HEART_RATE = 5
        const val METERS_DONE = 6
        const val ASCENT = 7
        const val AVERAGE_SPEED = 8
        const val IS_POSITION_LOST = 9
        const val IS_PAUSED_BY_USER = 10
        const val IS_AUTO_PAUSED = 11
        const val HAS_ROUTE = 12
        const val METERS_TO_TURN = 13
        const val IS_TURN_DUE = 14
        const val IS_OFF_ROUTE = 15
        const val IS_WRONG_WAY = 16
        const val IS_ON_APPROACH = 17
        const val METERS_LEFT = 18
        const val ASCENT_LEFT = 19
        const val ARRIVAL_SECONDS = 20
        const val COMPLETION = 21
        const val IS_RECORDING = 22
        const val IS_TURN_FINISH = 23
        const val SIZE = 24
    }

    /** The layout of [nativePanel]'s answer. */
    object Panel {
        const val STATE = 0
        const val HEART_RATE = 1
        const val TURN_METERS = 2
        const val IS_TURN_EMPHASISED = 3
        const val MAIN_METRIC = 4
        const val MAIN_VALUE = 5
        const val LINE_METRIC = 6
        const val LINE_VALUE = 7
        const val IS_TO_START = 8
        const val PROGRESS = 9
        const val SHARE = 10
        const val IS_MAIN_DIMMED = 11
        const val IS_TURN_DISTANCE_SHOWN = 12
        const val SECOND_LINE_METRIC = 13
        const val SECOND_LINE_VALUE = 14
        const val SIZE = 15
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
                SidePanelInput.AccentMode.entries.size,
                Metric.entries.size,
                Input.SIZE,
                Panel.SIZE,
            )
        check(sizes == own) { "The side panel's enums and layouts differ from the core's: $own, not $sizes" }
    }

    @JvmStatic
    private external fun nativeSizes(): IntArray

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
     * wearable::screen::GetCards of a session (SessionNative's), 0 before there is one, by the setting of the way back
     * (SessionNative.BACK_SETTING_*): by two, a [ScreenLists.Card] and 1 when it is enabled.
     */
    @JvmStatic
    external fun nativeCards(session: Long, backSetting: Int, countsLaps: Boolean): IntArray

    /** wearable::screen::GetNotice, as [PanelNotice]; the panel's turn, NaN without one. */
    @JvmStatic
    external fun nativeNotice(waiting: IntArray, metersToTurn: Double, isTurnEmphasised: Boolean): Int
}
