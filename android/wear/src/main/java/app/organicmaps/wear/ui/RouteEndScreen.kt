package app.organicmaps.wear.ui

import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.size
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.compose.LifecycleEventEffect
import androidx.wear.compose.material3.FilledTonalButton
import androidx.wear.compose.material3.Icon
import app.organicmaps.wear.R
import app.organicmaps.wear.route.EndChoice
import app.organicmaps.wear.route.EndRow
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.RouteEnd
import app.organicmaps.wear.route.canTakeWantedEnd
import app.organicmaps.wear.route.endRows
import app.organicmaps.wear.route.hasPoint
import app.organicmaps.wear.route.removePoint
import app.organicmaps.wear.route.setEnd
import app.organicmaps.wear.route.wantedEnd
import app.organicmaps.wear.ui.ScreenLists.PlaceAction

/**
 * What the [end] of the planned route may be, as RouteEndScreen in the watchOS app: my location, the point at the
 * other end, a place on the map, found or of the marks; the bin of the one there is. Of a round trip to look for its
 * start.
 */
@Composable
internal fun RouteEndScreen(state: AppState, end: RouteEnd, links: RouteEndLinks) {
    val navigator = state.navigator
    // Back from the search or the marks with nothing taken.
    LifecycleEventEffect(Lifecycle.Event.ON_RESUME) { navigator.wantedEnd = null }
    val rows = navigator.endRows(end, canLocate = state.locationLack == null)
    ListScreen(stringResource(end.title)) {
        for (row in rows) endRow(row, end) { state.choose(row, end, links) }
        if (navigator.hasPoint(end)) {
            deleteRow {
                navigator.removePoint(end)
                links.back()
            }
        }
    }
}

private val RouteEnd.title: Int
    get() =
        when (this) {
            RouteEnd.START, RouteEnd.LOOP_START -> R.string.choose_start_location
            RouteEnd.FINISH -> R.string.choose_destination
            RouteEnd.LOOP_TOWARDS -> R.string.watch_loop_towards
            RouteEnd.NEXT -> R.string.route_add_destination
        }

private fun ListRows.endRow(row: EndRow, end: RouteEnd, onClick: () -> Unit) {
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = onClick,
            modifier = modifier.semantics { if (row.isInUse) selected = true },
            transformation = transformation,
            icon = { EndIcon(row, end) },
            label = {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Marquee(row.label, Modifier.weight(1f))
                    if (row.isInUse) {
                        Icon(
                            painterResource(R.drawable.ic_check),
                            null,
                            Modifier.size(CHECK),
                            palette.good,
                        )
                    }
                }
            },
        )
    }
}

private val EndRow.label: String
    @Composable get() =
        when (choice) {
            EndChoice.MY_LOCATION -> stringResource(R.string.p2p_your_location)
            EndChoice.OTHER_END -> name
            EndChoice.ON_MAP -> stringResource(R.string.choose_on_map)
            EndChoice.SEARCH -> stringResource(R.string.search)
            EndChoice.MARKS -> stringResource(R.string.bookmarks)
        }

@Composable
private fun EndIcon(row: EndRow, end: RouteEnd) {
    val icon =
        when (row.choice) {
            EndChoice.MY_LOCATION -> R.drawable.ic_my_location

            // The first stop, or the chosen start.
            EndChoice.OTHER_END ->
                return if (end == RouteEnd.START) {
                    Letter(row.letter, palette.stop)
                } else {
                    Letter(row.letter, palette.start)
                }

            EndChoice.ON_MAP -> R.drawable.ic_map

            EndChoice.SEARCH -> R.drawable.ic_search

            EndChoice.MARKS -> R.drawable.ic_bookmarks
        }
    Icon(painterResource(icon), contentDescription = null)
}

private fun AppState.choose(row: EndRow, end: RouteEnd, links: RouteEndLinks) = when (row.choice) {
    EndChoice.MY_LOCATION, EndChoice.OTHER_END -> {
        if (!row.isInUse) navigator.setEnd(end, row.choice)
        links.back()
    }

    EndChoice.ON_MAP -> {
        // Without a finish it is asked for already: the cross ends that at once.
        navigator.wantedEnd = end.takeUnless { it == RouteEnd.FINISH && navigator.destination == null }
        links.map()
    }

    EndChoice.SEARCH -> {
        navigator.wantedEnd = end
        links.search()
    }

    EndChoice.MARKS -> {
        navigator.wantedEnd = end
        links.marks()
    }
}

/** What the place shown is taken for while an end of the route is wanted. */
internal val Navigator.wantedAction: PlaceAction?
    get() =
        when (wantedEnd.takeIf { canTakeWantedEnd }) {
            RouteEnd.START, RouteEnd.LOOP_START -> PlaceAction.ROUTE_FROM
            RouteEnd.FINISH, RouteEnd.LOOP_TOWARDS -> PlaceAction.ROUTE_TO
            RouteEnd.NEXT -> PlaceAction.ADD_DESTINATION
            null -> null
        }

/**
 * The place is the end wanted: the route is of the same points and one more; of a round trip to look for, back to its
 * settings.
 */
internal fun AppState.takeWantedEnd(name: String, lat: Double, lon: Double) {
    val end = navigator.wantedEnd ?: return
    clearSelection()
    dropPreviews()
    navigator.setEnd(end, EndChoice.ON_MAP, Navigator.Point(name, lat, lon))
    if (end.isOfLoop) opensLoops = true
}

/** Of a mark's page. */
internal fun ListRows.wantedRow(action: PlaceAction, onClick: () -> Unit) {
    row { modifier, transformation ->
        val look = action.look(pointKind = null)
        FilledTonalButton(
            onClick = onClick,
            modifier = modifier,
            transformation = transformation,
            icon = { Icon(painterResource(look.icon), contentDescription = null, tint = palette.flagTo) },
            label = { Marquee(stringResource(look.label)) },
        )
    }
}

private val CHECK = 16.dp
