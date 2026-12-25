package app.organicmaps.wear.ui

import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.offset
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import app.organicmaps.wear.R
import app.organicmaps.wear.map.Palette
import app.organicmaps.wear.map.SelectedPlace
import app.organicmaps.wear.route.Navigator
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.sin

/**
 * The place's buttons under its card on the map, as PlaceButtons in the watchOS app, in the phone's order: "Route
 * from", "Save" ("Add stop" when there is a route, and "Add destination" while it is planned), the direction there
 * while no route is planned, "Route to"; only "Add destination" with the heart while the next points are added; "Remove
 * stop" for a point of the route; only the heart while a route is followed. Along the bottom of the round screen: one
 * in the middle, two at the sides, three at the sides and in the middle, four spread; "Route to" is the main action.
 */
@Composable
internal fun BoxScope.PlaceRimButtons(state: AppState, screen: Dp) {
    val place = state.selection ?: return
    val title = state.selectionTitle
    val actions = placeActions(state, place, title)
    val radius = screen / 2 - RIM_BUTTON / 2 - RIM_GAP
    actions.zip(angles(actions.size)).forEach { (action, degrees) ->
        val angle = Math.toRadians(degrees.toDouble())
        val main = if (action.isMain) rememberMainAction(action.description, action.onClick) else null
        RoundButton(
            action.icon,
            action.description,
            Modifier
                .align(Alignment.Center)
                .offset(radius * sin(angle).toFloat(), radius * cos(angle).toFloat())
                .then(main?.modifier ?: Modifier),
            action.onClick,
            RoundLook(main, isGreen = false, tint = action.tint?.invoke(palette)),
        )
    }
}

// The buttons for the place, in the phone's order, by what the route allows now.
private fun placeActions(state: AppState, place: SelectedPlace, title: String): List<RimAction> {
    val navigator = state.navigator
    val isSaved = state.isSaved(place)
    val save =
        RimAction(
            if (isSaved) R.drawable.ic_heart_filled else R.drawable.ic_heart,
            if (isSaved) R.string.delete else R.string.save,
            tint = Palette::heart.takeIf { isSaved },
        ) { state.toggleSaved(place, title) }
    val route = { action: () -> Unit ->
        state.clearSelection()
        action()
    }
    return when {
        place.routePoint != null -> listOf(
            RimAction(R.drawable.ic_route_remove, R.string.placepage_remove_stop) {
                state.removeSelectedRoutePoint()
            },
        )

        navigator.isAppending && navigator.canAppendDestination -> listOf(
            save,
            RimAction(
                R.drawable.ic_route_add_next,
                R.string.route_add_destination,
                isMain = true,
                tint = Palette::action,
            ) {
                route { navigator.appendDestination(title, place.lat, place.lon) }
            },
        )

        !navigator.canChangeRoute -> listOf(save)

        else -> listOfNotNull(
            RimAction(R.drawable.ic_route_start, R.string.p2p_from_here) {
                route { navigator.routeFrom(title, place.lat, place.lon) }
            },
            if (navigator.canAddStop) {
                RimAction(R.drawable.ic_route_add_stop, R.string.placepage_add_stop) {
                    route { navigator.addStop(title, place.lat, place.lon) }
                }
            } else {
                save
            },
            RimAction(R.drawable.ic_route_add_next, R.string.route_add_destination) {
                route { navigator.appendDestination(title, place.lat, place.lon) }
            }.takeIf { navigator.canAppendDestination },
            RimAction(R.drawable.ic_direction, R.string.watch_direction) {
                state.showDirection(place, title)
            }.takeIf { state.offersDirection },
            RimAction(R.drawable.ic_route_finish, R.string.p2p_to_here, isMain = true, tint = Palette::action) {
                route { navigator.routeTo(title, place.lat, place.lon) }
            },
        )
    }
}

/** The place's card and buttons are up: a place is selected, and no route is being built. */
internal val AppState.showsPlaceCard: Boolean
    get() = selection != null && navigator.phase != Navigator.Phase.BUILDING

/** The card's distance from the bottom: over the highest of the buttons along the rim. */
internal fun placeCardBottom(state: AppState, screen: Dp): Dp {
    val place = state.selection ?: return 0.dp
    val highest = angles(placeActions(state, place, state.selectionTitle).size).maxOf { abs(it) }
    val radius = screen / 2 - RIM_BUTTON / 2 - RIM_GAP
    return screen / 2 - radius * cos(Math.toRadians(highest.toDouble())).toFloat() + RIM_BUTTON / 2 + RIM_GAP
}

private class RimAction(
    val icon: Int,
    val description: Int,
    val isMain: Boolean = false,
    /** White without one. */
    val tint: ((Palette) -> Color)? = null,
    val onClick: () -> Unit,
)

// From the bottom along the rim, as the watchOS bar spreads them.
private fun angles(count: Int): List<Float> = when (count) {
    1 -> listOf(0f)
    2 -> listOf(-STEP / 2, STEP / 2)
    3 -> listOf(-STEP, 0f, STEP)
    else -> listOf(-STEP * 3 / 2, -STEP / 2, STEP / 2, STEP * 3 / 2)
}

// The buttons' centers this far apart along the rim: close, so that the card above them stays low.
private const val STEP = 36f
