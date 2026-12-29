package app.organicmaps.wear.ui

import app.organicmaps.wear.core.SidePanelNative
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.RouteEnd

/**
 * What both watch apps list and in which order, from the core once (wearable/screen_lists.hpp), as MWMWatchLists on
 * watchOS: the menu, the settings, the workout's controls and its pages. The enums follow the core's order.
 */
internal object ScreenLists {
    enum class MenuEntry {
        STOP,
        PHONE_ROUTE,
        GO_ON_WITH_WATCH,
        STOP_PHONE,
        CLEAR_DIRECTION,
        SKIP_STOP,
        START_GROUP,
        RECORD,
        ROUND_TRIP,
        PLACE_GROUP,
        SEARCH,
        PICK_POINT,
        BOOKMARKS,
        TRAILS,
        MORE_GROUP,
        HISTORY,
        MAPS,
        LAYERS,
        SHARE_LOCATION,
        SETTINGS,
    }

    /** What can be done with the place chosen on the map (wearable::screen::PlaceAction). */
    enum class PlaceAction {
        ROUTE_TO,
        ROUTE_FROM,
        ADD_STOP,
        ADD_DESTINATION,
        REMOVE_POINT,
        DIRECTION,
        CLEAR_DIRECTION,
        ADD_TO_MARKS,
        REMOVE_FROM_MARKS,
        BY_POINTS,
    }

    enum class SettingsRow {
        OUTING_SCREEN_GROUP,
        PANEL,
        COMPASS,
        ZOOM_BUTTONS,
        APPEARANCE,
        START_COUNTDOWN,
        MAP_GROUP,
        AUTO_ZOOM,
        LARGE_LABELS,
        BOOKMARK_NAMES,
        OUTING_GROUP,
        AUTO_PAUSE,
        LAPS,
        STOP_CONFIRMATION,
        TURN_TAPS,
        VOICE,
        GPS_ACCURACY,
        MAX_HEART_RATE,
        ROUTING_OPTIONS,
        BACK_LEADS,
        SYSTEM_GROUP,
        UNITS,
        MOBILE_DATA,
        HEALTH_CONNECT,
        VERSION,
    }

    /** The controls as small cards (wearable::screen::Card). */
    enum class Card { PAUSE, CONTINUE, MARK, BACK, STOP, LAP }

    /** Shown pale and not pressed when not enabled. */
    data class CardItem(val card: Card, val isEnabled: Boolean)

    enum class Page { CONTROLS, FIELDS, AHEAD, MORE_FIELDS, ELEVATION, HEART_RATE }

    // The enums follow the core's by number: an entry added on one side only fails here, at once (review 9).
    init {
        val sizes = WearMapNative.nativeListSizes().toList()
        val own = listOf(MenuEntry.entries.size, SettingsRow.entries.size, Page.entries.size)
        check(sizes == own) { "The lists' enums differ from the core's: $own, not $sizes" }
    }

    @Suppress("LongParameterList")
    fun menu(
        isActive: Boolean,
        hasPhoneRoute: Boolean,
        isPhoneGuiding: Boolean,
        isRecording: Boolean,
        hasPosition: Boolean,
        hasDirection: Boolean,
    ): List<MenuEntry> = WearMapNative.nativeMenu(
        isActive,
        hasPhoneRoute,
        isPhoneGuiding,
        isRecording,
        hasPosition,
        hasDirection,
    ).map { MenuEntry.entries[it] }

    /** What of the menu is wanted during an outing, rows after its cards. */
    fun outingMenu(
        isPhoneGuiding: Boolean,
        hasPosition: Boolean,
        hasDirection: Boolean,
        canSkipStop: Boolean,
    ): List<MenuEntry> = WearMapNative.nativeOutingMenu(isPhoneGuiding, hasPosition, hasDirection, canSkipStop)
        .map { MenuEntry.entries[it] }

    /**
     * What can be done with the selected place now: the rules and their order are the core's. [isOnPage]: of the
     * place's own page.
     */
    @Suppress("LongParameterList")
    fun placeActions(
        phase: Navigator.Phase,
        isRecording: Boolean,
        isAlongTrack: Boolean,
        wantedEnd: RouteEnd?,
        isRoutePoint: Boolean,
        isDirectionTarget: Boolean,
        hasPhoneRoute: Boolean,
        isMarked: Boolean,
        canGoByPoints: Boolean,
        isOnPage: Boolean,
    ): List<PlaceAction> = WearMapNative.nativePlaceActions(
        phase.ordinal,
        isRecording,
        isAlongTrack,
        wantedEnd?.ordinal ?: -1,
        isRoutePoint,
        isDirectionTarget,
        hasPhoneRoute,
        isMarked,
        canGoByPoints,
        isOnPage,
    ).map { PlaceAction.entries[it] }

    fun settings(): List<SettingsRow> = WearMapNative.nativeSettings().map { SettingsRow.entries[it] }

    /**
     * Of a session (SessionNative's), 0 before there is one, by the setting of the way back
     * (SessionNative.BACK_SETTING_*): Back is enabled when SessionNative.nativeBackChoices offers something.
     */
    fun cards(session: Long, backSetting: Int, countsLaps: Boolean): List<CardItem> = SidePanelNative
        .nativeCards(session, backSetting, countsLaps)
        .toList()
        .chunked(2) { (card, isEnabled) -> CardItem(Card.entries[card], isEnabled != 0) }

    /** [heights] and [heartRates] are how many samples of the workout have them. */
    fun pages(
        hasAhead: Boolean,
        hasMoreFields: Boolean,
        hasRouteHeights: Boolean,
        heights: Int,
        heartRates: Int,
    ): List<Page> = WearMapNative.nativePages(hasAhead, hasMoreFields, hasRouteHeights, heights, heartRates).map {
        Page.entries[it]
    }
}
