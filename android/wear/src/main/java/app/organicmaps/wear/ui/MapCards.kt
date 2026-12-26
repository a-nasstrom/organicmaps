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
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.requiredSize
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.wrapContentHeight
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
import app.organicmaps.wear.map.View
import app.organicmaps.wear.map.distanceText
import app.organicmaps.wear.maps.MapDownloads
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.stopLetter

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
            state.model.distanceText(place.lat, place.lon),
        ).joinToString(SEPARATOR)
    val title = state.selectionTitle
    BottomCard(
        title,
        onClose = null,
        modifier = modifier,
        onOpen = onOpen,
    ) {
        // A point of the route with its mark, as on the map: the start's A, a stop's letter, the finish's flag.
        place.pointKind?.let { kind ->
            val index = place.routePoint?.let(state.navigator.stops::indexOf) ?: -1
            PointMark(kind, if (index >= 0) stopLetter(index) else "")
        }
        if (place.isDirection) DirectionMark(state.model.view)
        val told =
            LocalContext.current.placeFacts(
                types = null,
                state.model.distanceText(place.lat, place.lon),
                state.selectionElevation,
            )
        Box(Modifier.weight(1f)) { Subtitle(facts, Modifier.said(told)) }
    }
}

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
 * (MissingMapCard in the watchOS app): its name and size, and to download it; its progress while it downloads, and
 * in the words of the rows of Maps that it waits for a network or why it failed, with the button to download it again.
 * The cross closes it, and the map stays usable around it.
 */
@Composable
internal fun MissingMapCard(map: MissingMap, maps: MapsState, onClose: () -> Unit, modifier: Modifier = Modifier) {
    val context = LocalContext.current
    val download = maps.downloads.states[map.id]
    val failure = maps.downloads.failures[map.id]
    // What the download brings: the world maps and the terrain with the first map too (the core's).
    val size = Formatter.formatShortFileSize(context, rememberShownSize(maps, map.id, map.sizeBytes))
    BottomCard(map.name, onClose = onClose, modifier = modifier) {
        Box(Modifier.weight(1f)) {
            when {
                download == null -> Subtitle(size)

                download is MapDownloads.State.Downloading && !download.isWaiting -> Progress(download.progress)

                download == MapDownloads.State.Checking -> Progress(1f)

                // The button beside it retries.
                else -> Subtitle(
                    statusText(context, download, failure, tellsRetry = false),
                    Modifier.marquee(),
                    if (failure != null) palette.danger else MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }
        }
        // Not when the servers have no such file.
        if (downloadTap(download, failure) == RowTap.DOWNLOAD) {
            CardButton(
                R.drawable.ic_download,
                stringResource(if (download == null) R.string.downloader_download_map else R.string.downloader_retry),
                palette.good,
            ) { maps.download(map.id) }
        }
    }
}

/**
 * While one end of the route is chosen, the other is asked for, and the next point while they are added from the
 * route's overview (RoutePointHint in the watchOS app). The point is chosen on the map or found by the search; the
 * cross ends it. A finish chosen first is not asked about: its route starts at the user, once the position is known;
 * without the location access or with the location off none will come, only a start on the map helps.
 */
@Composable
internal fun RoutePointHint(
    navigator: Navigator,
    canLocate: Boolean,
    onSearch: () -> Unit,
    modifier: Modifier = Modifier,
) {
    val asksStart = navigator.wantedPoint == Navigator.PointKind.START
    val waits = asksStart && canLocate
    val title =
        when {
            waits -> R.string.watch_waiting_for_gps
            asksStart -> R.string.choose_start_location
            else -> R.string.choose_destination
        }
    BottomCard(
        stringResource(title),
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
        // Its target and the cross's one beside the other.
        modifier = Modifier.padding(end = touchTarget() - CARD_BUTTON - CARD_SPACING).cardTarget(onClick),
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
                .heightIn(min = touchTarget())
                .padding(10.dp)
                .wrapContentHeight(),
    )
}

// A card over the bottom of the map, for the round screen: the title across its width, running along its line rather
// than cut; under it what it tells, its actions and the cross, unless that is elsewhere.
@Composable
private fun BottomCard(
    title: String,
    onClose: (() -> Unit)?,
    modifier: Modifier = Modifier,
    onOpen: (() -> Unit)? = null,
    details: @Composable RowScope.() -> Unit,
) {
    val open =
        if (onOpen != null) {
            Modifier.clickable(onClickLabel = stringResource(R.string.details), role = Role.Button, onClick = onOpen)
        } else {
            Modifier.keepTouches()
        }
    Column(
        modifier =
            modifier
                .background(palette.panel.copy(alpha = MAP_CARD_ALPHA), RoundedCornerShape(MAP_CARD_CORNER))
                .then(open)
                .padding(start = 12.dp, end = 4.dp, top = 6.dp, bottom = if (onClose == null) 6.dp else 0.dp),
    ) {
        Title(title)
        Row(
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(CARD_SPACING),
        ) {
            details()
            if (onClose == null) return@Row
            Box(
                modifier = Modifier.cardTarget(onClose),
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

// Larger than its place in the card: over the title and under the card.
@Composable
private fun Modifier.cardTarget(onClick: () -> Unit) =
    size(CARD_BUTTON).requiredSize(touchTarget()).clickable(role = Role.Button, onClick = onClick)

// A touch on a panel over the map stays there, rather than reach the map under it.
internal fun Modifier.keepTouches() = pointerInput(Unit) {}

// A long name and coordinates run along their line, rather than cut: a second one makes the card too high.
@Composable
private fun Title(title: String) {
    Text(
        title,
        // The watchOS footnote, 13 points.
        style = MaterialTheme.typography.labelSmall,
        maxLines = 1,
        overflow = TextOverflow.Ellipsis,
        modifier = Modifier.padding(end = 8.dp).marquee(),
    )
}

@Composable
private fun Subtitle(
    text: String,
    modifier: Modifier = Modifier,
    color: Color = MaterialTheme.colorScheme.onSurfaceVariant,
) {
    if (text.isEmpty()) return
    Text(
        text,
        modifier = modifier,
        style = MaterialTheme.typography.bodyExtraSmall,
        color = color,
        maxLines = 1,
        overflow = TextOverflow.Ellipsis,
    )
}

@Composable
private fun Progress(progress: Float) {
    LinearProgressIndicator(
        progress = { progress },
        modifier = Modifier.toldProgress(R.string.downloading, progress).padding(top = 6.dp, bottom = 2.dp),
    )
}

internal const val MAP_CARD_ALPHA = 0.8f
private const val HINT_ALPHA = 0.75f
private const val CLOSE_ALPHA = 0.15f
internal val MAP_CARD_CORNER = 12.dp
private val MARK = 18.dp
private val CARD_BUTTON = 36.dp
private val CARD_SPACING = 2.dp
private val CARD_ICON = 28.dp

// The watchOS green of the download arrow.
