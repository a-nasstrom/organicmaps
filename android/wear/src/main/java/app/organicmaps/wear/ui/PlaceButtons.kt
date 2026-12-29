package app.organicmaps.wear.ui

import androidx.compose.foundation.layout.BoxScope
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.Dp
import app.organicmaps.wear.R
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.RouteEnd
import app.organicmaps.wear.route.addStop
import app.organicmaps.wear.route.appendDestination
import app.organicmaps.wear.route.isBuilding
import app.organicmaps.wear.ui.ScreenLists.PlaceAction

/**
 * What can be done with the selected place now, the core's actions in its order, the same as on Apple Watch
 * (wearable::screen::GetPlaceActions): each acts at once, back to the map.
 */
@Composable
internal fun BoxScope.PlaceDial(state: AppState, screen: Dp) {
    val actions =
        state.placeActions.map { action ->
            val look = action.look(state.selection?.pointKind)
            SpeedDialAction(action.ordinal, look.icon, look.label, look.tint, action.isMain) {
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

/** With the selected place, by what goes on: the core's rule. */
internal val AppState.placeActions: List<PlaceAction>
    get() {
        val place = selection ?: return emptyList()
        return ScreenLists.placeActions(
            phase = navigator.phase,
            isRecording = navigator.workout.isRunning,
            isAlongTrack = navigator.isFollowingTrack,
            wantedEnd = RouteEnd.NEXT.takeIf { navigator.isAppending },
            isRoutePoint = place.routePoint != null,
            isDirectionTarget = place.isDirection && direction.isSet,
            hasPhoneRoute = isShowingPhoneRoute,
            isMarked = isSaved(place),
            canGoByPoints = false,
            isOnPage = false,
        )
    }

/** At once. All but the marks close the place too. */
internal fun AppState.perform(action: PlaceAction) {
    val place = selection ?: return
    val title = selectionTitle

    fun route(change: Navigator.(String, Double, Double) -> Unit) {
        clearSelection()
        dropShown()
        navigator.change(title, place.lat, place.lon)
    }
    when (action) {
        PlaceAction.ROUTE_TO -> route(Navigator::routeTo)

        PlaceAction.ROUTE_FROM -> route(Navigator::routeFrom)

        PlaceAction.ADD_STOP -> route(Navigator::addStop)

        PlaceAction.ADD_DESTINATION -> route(Navigator::appendDestination)

        PlaceAction.REMOVE_POINT -> removeSelectedRoutePoint()

        PlaceAction.DIRECTION -> showDirection(place, if (isSelectionUnnamed) "" else title)

        PlaceAction.CLEAR_DIRECTION -> {
            clearSelection()
            direction.clear()
        }

        PlaceAction.ADD_TO_MARKS, PlaceAction.REMOVE_FROM_MARKS -> toggleSaved(place, title)

        PlaceAction.BY_POINTS -> error("Not offered here yet")
    }
}

/** The way on, in the action's color. */
internal val PlaceAction.isMain: Boolean
    get() = this == PlaceAction.ROUTE_TO || this == PlaceAction.ADD_DESTINATION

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

        PlaceAction.BY_POINTS -> error("Not offered here yet")
    }
}
