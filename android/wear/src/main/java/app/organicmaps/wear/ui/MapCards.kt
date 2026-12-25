package app.organicmaps.wear.ui

import android.text.format.Formatter
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.drawscope.drawIntoCanvas
import androidx.compose.ui.graphics.nativeCanvas
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.LinearProgressIndicator
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.map.MarkPartsPainter
import app.organicmaps.wear.map.MissingMap
import app.organicmaps.wear.map.SelectedPlace
import app.organicmaps.wear.map.View
import app.organicmaps.wear.map.distanceTo
import app.organicmaps.wear.maps.MapDownloads
import app.organicmaps.wear.route.Navigator

/**
 * The place selected on the map in a card over it, as the phone's place page preview (PlaceCard in the watchOS app):
 * what it is called, its height and how far it is; a tap opens its page, the cross at the map's top right closes it.
 * What can be done with it is in the dial under it (PlaceDial).
 */
@Composable
internal fun PlaceCard(state: AppState, onOpen: () -> Unit, modifier: Modifier = Modifier) {
    val place = state.selection ?: return
    val facts =
        listOfNotNull(
            state.selectionElevation?.let(PlaceTexts::altitude),
            state.distanceText(place),
        ).joinToString(SEPARATOR)
    val title = state.selectionTitle
    BottomCard(
        CardTitle(title, isCoordinates = state.isSelectionUnnamed),
        onClose = null,
        modifier = modifier,
        onOpen = onOpen,
    ) {
        // A point of the route with its mark, as on the map: the start's A, a stop's letter, the finish's flag.
        place.pointKind?.let { kind ->
            val index = place.routePoint?.let(state.navigator.stops::indexOf) ?: -1
            PointMark(kind, if (index >= 0) state.navigator.letter(index) else "")
        }
        if (place.isDirection) DirectionMark(state.model.view)
        Box(Modifier.weight(1f)) { Subtitle(facts) }
    }
}

/** From the user; the direction's as on the map: another formula may round it to another number beside it. */
internal fun AppState.distanceText(place: SelectedPlace): String? =
    direction.drawn?.distance?.takeIf { place.isDirection && it.isNotEmpty() }
        ?: model.distanceTo(place.lat, place.lon)?.let(PlaceTexts::distance)

// The mark of the direction's point, as on the map.
@Composable
private fun DirectionMark(view: View) {
    val density = LocalDensity.current.density
    val painter = remember(density) { MarkPartsPainter(density, WearMapNative::nativeDirectionMark) }
    Canvas(Modifier.size(MARK)) {
        drawIntoCanvas { painter.draw(it.nativeCanvas, view, kind = false, center.x to center.y) }
    }
}

@Composable
private fun PointMark(kind: Navigator.PointKind, letter: String) {
    if (kind == Navigator.PointKind.FINISH) {
        Icon(
            painterResource(R.drawable.ic_route_finish),
            contentDescription = null,
            tint = palette.flagOfFinish,
            modifier = Modifier.size(MARK),
        )
        return
    }
    val isStart = kind == Navigator.PointKind.START
    Box(
        Modifier.size(MARK).background(Color(if (isStart) AppState.START_COLOR else AppState.STOP_COLOR), CircleShape),
        contentAlignment = Alignment.Center,
    ) {
        Text(
            if (isStart) "A" else letter,
            style = MaterialTheme.typography.labelSmall,
            fontWeight = FontWeight.Bold,
        )
    }
}

/**
 * A region without a map on the watch in the middle of the screen, as the phone offers the country seen
 * (MissingMapCard in the watchOS app): its name and size, and to download it; its progress while it downloads. The
 * cross closes it, and the map stays usable around it.
 */
@Composable
internal fun MissingMapCard(map: MissingMap, maps: MapsState, onClose: () -> Unit, modifier: Modifier = Modifier) {
    val download = maps.downloads.states[map.id]
    // What the download brings: the world maps and the terrain with the first map too (the core's).
    val size = Formatter.formatShortFileSize(LocalContext.current, rememberShownSize(maps, map.id, map.sizeBytes))
    val offered = download == null || download == MapDownloads.State.Failed
    BottomCard(CardTitle(map.name), onClose = onClose, modifier = modifier) {
        Box(Modifier.weight(1f)) {
            when (download) {
                is MapDownloads.State.Downloading -> Progress(download.progress)
                MapDownloads.State.Checking -> Progress(1f)
                else -> Subtitle(size)
            }
        }
        if (offered) {
            CardButton(
                R.drawable.ic_download,
                stringResource(R.string.downloader_download_map),
                palette.good,
            ) { maps.download(map.id) }
        }
    }
}

/**
 * While one end of the route is chosen, the other is asked for, and the next point while they are added from the
 * route's overview (RoutePointHint in the watchOS app). The point is chosen on the map or found by the search; the
 * cross ends it. A finish chosen first is not asked about: its route starts at the user, once the position is known;
 * without the location access none will come, only a start on the map helps.
 */
@Composable
internal fun RoutePointHint(
    navigator: Navigator,
    hasLocationAccess: Boolean,
    onSearch: () -> Unit,
    modifier: Modifier = Modifier,
) {
    val asksStart = navigator.wantedPoint == Navigator.PointKind.START
    val waits = asksStart && hasLocationAccess
    val title =
        when {
            waits -> R.string.watch_waiting_for_gps
            asksStart -> R.string.choose_start_location
            else -> R.string.choose_destination
        }
    BottomCard(
        CardTitle(stringResource(title)),
        onClose = navigator::stopAsking,
        modifier = modifier,
    ) {
        Box(Modifier.weight(1f)) {
            Icon(
                painterResource(if (asksStart && !waits) R.drawable.ic_route_start else R.drawable.ic_route_finish),
                contentDescription = null,
                tint = palette.flagOfFinish,
                modifier = Modifier.size(CARD_ICON),
            )
        }
        if (!waits) CardButton(R.drawable.ic_search, stringResource(R.string.search), palette.primaryText, onSearch)
    }
}

@Composable
private fun CardButton(icon: Int, description: String, tint: Color, onClick: () -> Unit) {
    Box(
        modifier = Modifier.size(CLOSE_TARGET).clickable(role = Role.Button, onClick = onClick),
        contentAlignment = Alignment.Center,
    ) {
        Icon(
            painterResource(icon),
            contentDescription = description,
            tint = tint,
            modifier = Modifier.size(CARD_ICON),
        )
    }
}

/**
 * Without country maps on the watch, where to get them, in the middle of the map (NoMapsHint in the watchOS app): a
 * tap opens the maps.
 */
@Composable
internal fun NoMapsHint(onMaps: () -> Unit, modifier: Modifier = Modifier) {
    Text(
        stringResource(R.string.downloader_no_downloaded_maps_title),
        style = MaterialTheme.typography.bodySmall,
        color = palette.primaryText,
        textAlign = TextAlign.Center,
        modifier =
            modifier
                .background(palette.panel.copy(alpha = HINT_ALPHA), RoundedCornerShape(MAP_CARD_CORNER))
                .clickable(role = Role.Button, onClick = onMaps)
                .padding(10.dp),
    )
}

// A card over the bottom of the map, for the round screen: the title across its width, running along its line rather
// than cut; under it what it tells, its actions and the cross, unless that is elsewhere.
@Composable
private fun BottomCard(
    title: CardTitle,
    onClose: (() -> Unit)?,
    modifier: Modifier = Modifier,
    onOpen: (() -> Unit)? = null,
    details: @Composable RowScope.() -> Unit,
) {
    val open =
        if (onOpen != null) Modifier.clickable(role = Role.Button, onClick = onOpen) else Modifier.keepTouches()
    Column(
        modifier =
            modifier
                .background(palette.panel.copy(alpha = MAP_CARD_ALPHA), RoundedCornerShape(MAP_CARD_CORNER))
                .then(open)
                .padding(start = 12.dp, end = 4.dp, top = 6.dp, bottom = if (onClose == null) 6.dp else 0.dp),
    ) {
        Title(title)
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(2.dp)) {
            details()
            if (onClose == null) return@Row
            Box(
                modifier = Modifier.size(CLOSE_TARGET).clickable(role = Role.Button, onClick = onClose),
                contentAlignment = Alignment.Center,
            ) {
                Icon(
                    painterResource(R.drawable.ic_close),
                    contentDescription = stringResource(R.string.close),
                    tint = palette.primaryText,
                    modifier =
                        Modifier
                            .background(palette.primaryText.copy(alpha = CLOSE_ALPHA), CircleShape)
                            .padding(5.dp)
                            .size(16.dp),
                )
            }
        }
    }
}

// A touch on a panel over the map stays there, rather than reach the map under it.
internal fun Modifier.keepTouches() = pointerInput(Unit) {}

// A long name runs along its line, rather than cut; coordinates read at a glance on two lines, at font scale 1.3 too.
@Composable
private fun Title(title: CardTitle) {
    val text = title.text
    if (title.isCoordinates) {
        Text(
            text.replace(", ", ",\n"),
            style = MaterialTheme.typography.labelSmall,
            maxLines = 2,
            modifier = Modifier.padding(end = 8.dp),
        )
        return
    }
    Text(
        text,
        // The watchOS footnote, 13 points.
        style = MaterialTheme.typography.labelSmall,
        maxLines = 1,
        modifier = Modifier.padding(end = 8.dp).marquee(),
    )
}

/** A card's title; coordinates are read at a glance on two lines. */
private class CardTitle(val text: String, val isCoordinates: Boolean = false)

@Composable
private fun Subtitle(text: String) {
    if (text.isEmpty()) return
    Text(
        text,
        style = MaterialTheme.typography.bodyExtraSmall,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
        maxLines = 1,
        overflow = TextOverflow.Ellipsis,
    )
}

@Composable
private fun Progress(progress: Float) {
    LinearProgressIndicator(progress = { progress }, modifier = Modifier.padding(top = 6.dp, bottom = 2.dp))
}

internal const val MAP_CARD_ALPHA = 0.8f
private const val HINT_ALPHA = 0.75f
private const val CLOSE_ALPHA = 0.15f
internal val MAP_CARD_CORNER = 12.dp
private val MARK = 18.dp
private val CLOSE_TARGET = 36.dp
private val CARD_ICON = 28.dp

// The watchOS green of the download arrow.
