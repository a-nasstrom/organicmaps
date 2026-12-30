package app.organicmaps.wear.ui

import androidx.compose.foundation.layout.BoxScope
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.Dp
import app.organicmaps.wear.R
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.addStop
import app.organicmaps.wear.route.isBuilding
import app.organicmaps.wear.route.routeFrom
import app.organicmaps.wear.route.wantedEnd
import app.organicmaps.wear.route.wantedPoint
import app.organicmaps.wear.ui.ScreenLists.PlaceAction

/**
 * What can be done with the selected place now, the core's actions in its order, the same as on Apple Watch
 * (wearable::screen::GetPlaceActions): each acts at once, back to the map.
 */
@Composable
internal fun BoxScope.PlaceDial(state: AppState, screen: Dp) {
    val actions =
        state.placeActions(isOnPage = false).map { action ->
            val look = action.look(state.selection?.pointKind)
            SpeedDialAction(action.ordinal, look.icon, look.label, state.tint(action, look), state.isMain(action)) {
                state.perform(action)
                state.clearSelection()
            }.apply { word = look.word }
        }
    if (actions.isEmpty()) return
    SpeedDial(
        SpeedDialContent("place", R.string.watch_place_actions, actions),
        screen,
        state.isPlaceDialOpen,
        state::openPlaceDial,
    )
    // With the wrist down it is folded.
    DisposableEffect(Unit) { onDispose { state.openPlaceDial(false) } }
}

/** The place's card and buttons are up: a place is selected, and no route is being built. */
internal val AppState.showsPlaceCard: Boolean
    get() = selection != null && !navigator.isBuilding

/** With the selected place, by what goes on: the core's rule. [isOnPage]: of the place's page, not of the map. */
internal fun AppState.placeActions(isOnPage: Boolean): List<PlaceAction> {
    val place = selection ?: return emptyList()
    return ScreenLists.placeActions(
        phase = navigator.phase,
        isRecording = navigator.workout.isRunning,
        isAlongTrack = navigator.isFollowingTrack,
        wantedEnd = navigator.wantedEnd,
        isRoutePoint = place.routePoint != null,
        isDirectionTarget = place.isDirection && direction.isSet,
        hasPhoneRoute = isShowingPhoneRoute,
        isMarked = isSaved(place),
        canGoByPoints = navigator.wantedPoint == null && !isPhoneGuiding,
        isOnPage = isOnPage,
    )
}

// The rows of a round trip have words of their own for a place without a name.
private val AppState.nameOfWanted: String
    get() = if (isSelectionUnnamed && navigator.wantedEnd?.isOfLoop == true) "" else selectionTitle

/** At once. All but the marks close the place too. */
internal fun AppState.perform(action: PlaceAction) {
    val place = selection ?: return
    val title = selectionTitle
    if (action == navigator.wantedAction) return takeWantedEnd(nameOfWanted, place.lat, place.lon)

    fun route(drop: () -> Unit = ::dropShown, change: Navigator.(String, Double, Double) -> Unit) {
        clearSelection()
        drop()
        navigator.change(title, place.lat, place.lon)
    }
    when (action) {
        PlaceAction.ROUTE_TO -> route(change = Navigator::routeTo)

        PlaceAction.ROUTE_FROM -> route(change = Navigator::routeFrom)

        PlaceAction.BY_POINTS -> startDraft()

        // The points of the route planned stay: it only gets one more.
        PlaceAction.ADD_STOP -> route(::dropPreviews, Navigator::addStop)

        // Only while it is wanted.
        PlaceAction.ADD_DESTINATION -> Unit

        PlaceAction.REMOVE_POINT -> removeSelectedRoutePoint()

        PlaceAction.DIRECTION -> showDirection(place, if (isSelectionUnnamed) "" else title)

        PlaceAction.CLEAR_DIRECTION -> {
            clearSelection()
            direction.clear()
        }

        PlaceAction.ADD_TO_MARKS, PlaceAction.REMOVE_FROM_MARKS -> toggleSaved(place, title)
    }
}

/** The way on, by the main action's gesture: the end of the route wanted too. */
internal fun AppState.isMain(action: PlaceAction): Boolean =
    action == PlaceAction.ROUTE_TO || action == navigator.wantedAction

@Composable
internal fun AppState.tint(action: PlaceAction, look: PlaceActionLook): Color =
    if (isMain(action)) palette.flagTo else look.tint

/** The place's page stays then. */
internal val PlaceAction.isMark: Boolean
    get() = this == PlaceAction.ADD_TO_MARKS || this == PlaceAction.REMOVE_FROM_MARKS

/** [word]: beside its button on the map, where the label is too long for it. */
internal class PlaceActionLook(val icon: Int, val label: Int, val tint: Color, val word: Int = label)

/** [pointKind]: the place is this point of the route. */
@Composable
internal fun PlaceAction.look(pointKind: Navigator.PointKind?): PlaceActionLook {
    val white = palette.primaryText
    return when (this) {
        PlaceAction.ROUTE_TO ->
            PlaceActionLook(R.drawable.ic_route_finish, R.string.p2p_to_here, palette.flagTo)

        PlaceAction.ROUTE_FROM -> PlaceActionLook(R.drawable.ic_route_start, R.string.p2p_from_here, white)

        PlaceAction.ADD_STOP ->
            PlaceActionLook(
                R.drawable.ic_route_add_stop,
                R.string.placepage_add_stop,
                white,
                word = R.string.watch_add_stop_short,
            )

        PlaceAction.ADD_DESTINATION ->
            PlaceActionLook(
                R.drawable.ic_route_add_next,
                R.string.route_add_destination,
                palette.flagTo,
                word = R.string.watch_add_destination_short,
            )

        PlaceAction.REMOVE_POINT -> {
            val isStop = pointKind == Navigator.PointKind.STOP
            val label = if (isStop) R.string.placepage_remove_stop else R.string.delete
            PlaceActionLook(R.drawable.ic_route_remove, label, palette.bin)
        }

        PlaceAction.DIRECTION -> PlaceActionLook(R.drawable.ic_direction, R.string.watch_direction, white)

        PlaceAction.CLEAR_DIRECTION ->
            PlaceActionLook(R.drawable.ic_route_remove, R.string.watch_clear_direction, palette.bin)

        PlaceAction.ADD_TO_MARKS ->
            PlaceActionLook(R.drawable.ic_heart, R.string.watch_add_to_marks, palette.heartOutline)

        PlaceAction.REMOVE_FROM_MARKS ->
            PlaceActionLook(
                R.drawable.ic_heart_filled,
                R.string.watch_remove_from_marks,
                palette.heartFilled,
                word = R.string.watch_remove_from_marks_short,
            )

        PlaceAction.BY_POINTS -> PlaceActionLook(R.drawable.ic_by_points, R.string.watch_by_points, palette.accent)
    }
}
