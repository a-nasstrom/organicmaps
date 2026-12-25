package app.organicmaps.wear.ui

import android.content.ActivityNotFoundException
import android.content.Context
import android.content.Intent
import android.net.Uri
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.wear.compose.foundation.lazy.TransformingLazyColumn
import androidx.wear.compose.foundation.lazy.rememberTransformingLazyColumnState
import androidx.wear.compose.material3.ChildButton
import androidx.wear.compose.material3.FilledTonalButton
import androidx.wear.compose.material3.FilledTonalIconButton
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.ListSubHeader
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.ScreenScaffold
import androidx.wear.compose.material3.Text
import androidx.wear.compose.material3.lazy.rememberTransformationSpec
import app.organicmaps.wear.R
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.core.WearStrings
import app.organicmaps.wear.map.OpeningHours
import app.organicmaps.wear.map.PlaceInfo
import app.organicmaps.wear.map.SelectedPlace
import app.organicmaps.wear.map.distanceTo
import java.util.Calendar

/**
 * A place selected on the map, as the phone's place page without editing (PlaceScreen in the watchOS app). At once:
 * its name, kind, distance, height and whether it is open now, and the heart that saves it; the route buttons come
 * with routes (W3.2). "Details" shows the rest: the week, its phone and other details, its descriptions and its
 * coordinates, and sharing it through the phone.
 */
@Composable
internal fun PlaceScreen(state: AppState, place: SelectedPlace, onRoute: () -> Unit) {
    val context = LocalContext.current
    val info = state.selectionInfo.takeIf { state.selection?.id == place.id }
    val title = state.selectionTitle
    val subject =
        if (title.isEmpty()) {
            stringResource(R.string.share_place_subject_default)
        } else {
            stringResource(R.string.share_place_subject, title)
        }
    var showsDetails by remember { mutableStateOf(false) }
    val listState = rememberTransformingLazyColumnState()
    val spec = rememberTransformationSpec()
    ScreenScaffold(scrollState = listState) { contentPadding ->
        TransformingLazyColumn(state = listState, contentPadding = contentPadding) {
            val rows = ListRows(this, spec)
            rows.plain { PlaceHeader(state, place, info, title) }
            rows.plain { PlaceActions(state, place, title, onRoute) }
            rows.row { modifier, transformation ->
                FilledTonalButton(
                    onClick = { showsDetails = !showsDetails },
                    modifier = modifier,
                    transformation = transformation,
                ) {
                    Text(stringResource(R.string.details), modifier = Modifier.weight(1f))
                    Icon(
                        painterResource(if (showsDetails) R.drawable.ic_expand_less else R.drawable.ic_expand_more),
                        contentDescription = null,
                    )
                }
            }
            if (showsDetails) {
                rows.details(context, place, info)
                rows.shareRow { state.share(place.lat, place.lon, title, subject) }
            }
        }
    }
}

private fun ListRows.details(context: Context, place: SelectedPlace, info: PlaceInfo?) {
    if (info != null && info.openingHours.isNotEmpty()) openingHours(info.openingHours)
    if (info != null) {
        properties(context, info)
        descriptions(info)
    }
    row { modifier, transformation ->
        val formats = remember(place.id) { WearMapNative.nativeFormatCoordinates(place.lat, place.lon) }
        var format by remember(place.id) { mutableIntStateOf(0) }
        // A tap shows the next format, as on the phone.
        ChildButton(
            onClick = { format = (format + 1) % maxOf(formats.size, 1) },
            modifier = modifier,
            transformation = transformation,
            icon = { Icon(painterResource(R.drawable.ic_coordinates), contentDescription = null) },
            label = { Marquee(formats.getOrElse(format) { "" }, style = MaterialTheme.typography.bodySmall) },
        )
    }
}

internal fun ListRows.shareRow(onShare: () -> Unit) {
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = onShare,
            modifier = modifier,
            transformation = transformation,
            icon = { Icon(painterResource(R.drawable.ic_share), contentDescription = null) },
            label = { Marquee(stringResource(R.string.share)) },
        )
    }
}

/**
 * The phone's buttons under its place page (PlaceButtons in the watchOS app): the route from it, a stop or the heart,
 * the next destination, the route to it; while choosing the next destination, the heart and that only; for a point
 * of the planned route, its removal. Icons only, as large as they fit.
 */
@Composable
private fun PlaceActions(state: AppState, place: SelectedPlace, title: String, onRoute: () -> Unit) {
    val navigator = state.navigator
    val route = { action: () -> Unit ->
        state.clearSelection()
        action()
        onRoute()
    }
    Row(
        modifier = Modifier.fillMaxWidth().padding(horizontal = 4.dp),
        horizontalArrangement = Arrangement.spacedBy(4.dp, Alignment.CenterHorizontally),
    ) {
        if (place.routePoint != null) {
            ActionButton(R.drawable.ic_route_remove, R.string.placepage_remove_stop) {
                state.removeSelectedRoutePoint()
                onRoute()
            }
            return@Row
        }
        val save = @Composable { SaveButton(state, place, title) }
        if (navigator.isAppending && navigator.canAppendDestination) {
            save()
            ActionButton(R.drawable.ic_route_add_next, R.string.route_add_destination, palette.action) {
                route { navigator.appendDestination(title, place.lat, place.lon) }
            }
            return@Row
        }
        // A place does not change the route being followed: it can only be saved.
        if (!navigator.canChangeRoute) {
            save()
            return@Row
        }
        ActionButton(R.drawable.ic_route_start, R.string.p2p_from_here) {
            route { navigator.routeFrom(title, place.lat, place.lon) }
        }
        if (navigator.canAddStop) {
            ActionButton(R.drawable.ic_route_add_stop, R.string.placepage_add_stop) {
                route { navigator.addStop(title, place.lat, place.lon) }
            }
        } else {
            save()
        }
        // A planned route grows by the next point after its finish, as the phone's "Add destination".
        if (navigator.canAppendDestination) {
            ActionButton(R.drawable.ic_route_add_next, R.string.route_add_destination) {
                route { navigator.appendDestination(title, place.lat, place.lon) }
            }
        }
        if (state.offersDirection) {
            ActionButton(R.drawable.ic_direction, R.string.watch_direction) {
                state.showDirection(place, title)
                onRoute()
            }
        }
        val routeTo = { route { navigator.routeTo(title, place.lat, place.lon) } }
        val main = rememberMainAction(R.string.p2p_to_here, routeTo)
        ActionButton(R.drawable.ic_route_finish, R.string.p2p_to_here, palette.action, main, routeTo)
    }
}

@Composable
private fun SaveButton(state: AppState, place: SelectedPlace, title: String) {
    val isSaved = state.isSaved(place)
    ActionButton(
        if (isSaved) R.drawable.ic_heart_filled else R.drawable.ic_heart,
        if (isSaved) R.string.delete else R.string.save,
        if (isSaved) palette.heart else palette.primaryText,
    ) { state.toggleSaved(place, title) }
}

@Composable
private fun ActionButton(
    icon: Int,
    description: Int,
    tint: Color = palette.primaryText,
    main: MainAction? = null,
    onClick: () -> Unit,
) {
    FilledTonalIconButton(
        onClick = onClick,
        modifier = Modifier.size(ACTION_BUTTON).then(main?.modifier ?: Modifier),
    ) {
        val face =
            @Composable {
                Icon(
                    painterResource(icon),
                    contentDescription = stringResource(description),
                    tint = tint,
                    modifier = Modifier.size(ACTION_ICON),
                )
            }
        if (main == null) face() else main.Hint(face)
    }
}

// The name, the second name, its kind with the distance and the height in one line, whether it is open now.
@Composable
private fun PlaceHeader(state: AppState, place: SelectedPlace, info: PlaceInfo?, title: String) {
    val context = LocalContext.current
    val elevation = info?.elevation ?: state.selectionElevation.takeIf { state.selection?.id == place.id }
    val facts =
        listOfNotNull(
            info?.types?.takeIf { it.isNotEmpty() },
            state.model.distanceTo(place.lat, place.lon)?.let(PlaceTexts::distance),
            elevation?.let(PlaceTexts::altitude),
        )
    // Centered, as the top of a round screen is narrow.
    Column(
        modifier = Modifier.fillMaxWidth().padding(horizontal = HEADER_PADDING, vertical = 4.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Text(
            title,
            style = MaterialTheme.typography.titleMedium,
            maxLines = 1,
            textAlign = TextAlign.Center,
            modifier = Modifier.marquee(),
        )
        if (info != null && info.secondaryTitle.isNotEmpty()) {
            Text(
                info.secondaryTitle,
                style = MaterialTheme.typography.bodySmall,
                maxLines = 1,
                textAlign = TextAlign.Center,
            )
        }
        // In one line as the phone's subtitle, to keep the buttons in sight.
        if (facts.isNotEmpty()) {
            Text(
                facts.joinToString(SEPARATOR),
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                maxLines = 1,
                textAlign = TextAlign.Center,
                modifier = Modifier.marquee(),
            )
        }
        if (info != null && info.openingHours.isNotEmpty()) {
            PlaceTexts.status(context, info.openingHours, System.currentTimeMillis())?.let { status ->
                Text(
                    status.state + (status.details?.let { SEPARATOR + it } ?: ""),
                    style = MaterialTheme.typography.bodySmall,
                    color = if (status.isOpen) palette.good else palette.danger,
                    maxLines = 1,
                    textAlign = TextAlign.Center,
                    modifier = Modifier.marquee(),
                )
            }
        }
    }
}

// Whether it is open now and when that changes, in the phone's words, then the week from today.
private fun ListRows.openingHours(hours: String) {
    plain {
        val context = LocalContext.current
        val status = PlaceTexts.status(context, hours, System.currentTimeMillis())
        Row(
            modifier = Modifier.fillMaxWidth().padding(horizontal = HEADER_PADDING, vertical = 4.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Icon(
                painterResource(R.drawable.ic_operating_hours),
                contentDescription = null,
                modifier = Modifier.size(18.dp),
            )
            Spacer(Modifier.width(8.dp))
            Column {
                if (status != null) {
                    Marquee(status.state, color = if (status.isOpen) palette.good else palette.danger)
                    status.details?.let {
                        Text(
                            it,
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                        )
                    }
                } else {
                    // Hours that cannot be read now are shown as written, as on the phone.
                    Marquee(hours, style = MaterialTheme.typography.bodySmall)
                }
            }
        }
    }
    val week = OpeningHours.week(hours, Calendar.getInstance().get(Calendar.DAY_OF_WEEK)) ?: return
    week.forEachIndexed { index, day ->
        plain {
            val context = LocalContext.current
            Row(modifier = Modifier.fillMaxWidth().padding(horizontal = WEEK_PADDING, vertical = 2.dp)) {
                Text(
                    PlaceTexts.days(day),
                    style = MaterialTheme.typography.bodySmall,
                    fontWeight = if (index == 0) FontWeight.SemiBold else FontWeight.Normal,
                    modifier = Modifier.weight(1f),
                )
                Text(
                    PlaceTexts.hours(context, day),
                    style = MaterialTheme.typography.bodySmall,
                    color =
                        if (day.allDay || day.shifts.isNotEmpty()) {
                            MaterialTheme.colorScheme.onSurface
                        } else {
                            MaterialTheme.colorScheme.onSurfaceVariant
                        },
                )
            }
        }
    }
}

// The rows of the phone's place page that a watch can use: no links to open in a browser.
private fun ListRows.properties(context: Context, info: PlaceInfo) {
    for (phone in info.phones) {
        // The watch calls through its own phone app, when it has one, as from Contacts.
        val dial = Intent(Intent.ACTION_DIAL, Uri.parse("tel:" + phone.filter { it.isDigit() || it == '+' }))
        property(R.drawable.ic_phone, phone) { start(context, dial) }
    }
    if (info.cuisines.isNotEmpty()) property(R.drawable.ic_cuisine, info.cuisines)
    if (info.wheelchair.isNotEmpty()) property(R.drawable.ic_wheelchair, info.wheelchair)
    info.hasInternet?.let { has ->
        property(R.drawable.ic_wifi, context.getString(if (has) R.string.yes_available else R.string.no_available))
    }
    if (info.hasAtm) property(R.drawable.ic_atm, WearStrings.localizedType("amenity-atm"))
    if (info.level.isNotEmpty()) property(R.drawable.ic_floor, info.level)
    if (info.operatorName.isNotEmpty()) {
        property(R.drawable.ic_operator, context.getString(R.string.operator, info.operatorName))
    }
}

private fun ListRows.property(icon: Int, text: String, onClick: (() -> Unit)? = null) {
    if (onClick != null) {
        row { modifier, transformation ->
            ChildButton(
                onClick = onClick,
                modifier = modifier,
                transformation = transformation,
                icon = {
                    Icon(painterResource(icon), contentDescription = null, modifier = Modifier.size(PROPERTY_ICON))
                },
                label = { Marquee(text, style = MaterialTheme.typography.bodySmall) },
            )
        }
        return
    }
    plain {
        Row(
            modifier = Modifier.fillMaxWidth().padding(horizontal = HEADER_PADDING, vertical = 6.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Icon(painterResource(icon), contentDescription = null, modifier = Modifier.size(PROPERTY_ICON))
            Spacer(Modifier.width(8.dp))
            Text(text, style = MaterialTheme.typography.bodySmall)
        }
    }
}

private fun ListRows.descriptions(info: PlaceInfo) {
    if (info.description.isNotEmpty()) plain { ExpandableText(info.description) }
    val wiki = PlaceTexts.plainText(info.wikiDescription)
    if (wiki.isNotEmpty()) {
        row { modifier, transformation ->
            ListSubHeader(modifier = modifier, transformation = transformation) { Text(WIKIPEDIA) }
        }
        plain { ExpandableText(wiki) }
    }
}

// A few lines of a long text; a tap shows all of it.
@Composable
private fun ExpandableText(text: String) {
    var isExpanded by remember { mutableStateOf(false) }
    Text(
        text,
        style = MaterialTheme.typography.bodySmall,
        maxLines = if (isExpanded) Int.MAX_VALUE else COLLAPSED_LINES,
        overflow = TextOverflow.Ellipsis,
        modifier =
            Modifier
                .fillMaxWidth()
                .clickable { isExpanded = !isExpanded }
                .padding(horizontal = HEADER_PADDING, vertical = 4.dp),
    )
}

private fun start(context: Context, intent: Intent) {
    try {
        context.startActivity(intent)
    } catch (_: ActivityNotFoundException) {
        // A watch without a phone app has nothing to call with.
    }
}

internal const val SEPARATOR = " • "
private const val WIKIPEDIA = "Wikipedia"
private const val COLLAPSED_LINES = 5
private val ACTION_ICON = 24.dp
private val ACTION_BUTTON = 44.dp

// The watchOS app's blue of "Route to".
private val PROPERTY_ICON = 20.dp

// As the buttons' content, so that text rows line up with them.
private val HEADER_PADDING = 14.dp
private val WEEK_PADDING = 16.dp

// The watchOS system colors on a dark screen: the heart red, open green, closed red.
