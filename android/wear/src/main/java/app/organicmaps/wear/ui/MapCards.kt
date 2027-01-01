package app.organicmaps.wear.ui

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
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.map.MarkPartsPainter
import app.organicmaps.wear.map.View
import app.organicmaps.wear.map.distanceText
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.letterOfStop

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
        modifier = modifier,
        onOpen = onOpen,
    ) {
        // A point of the route with its mark, as on the map: the start's A, a stop's letter, the finish's flag.
        place.pointKind?.let { kind ->
            val index = place.routePoint?.let(state.navigator.stops::indexOf) ?: -1
            PointMark(kind, if (index >= 0) state.navigator.letterOfStop(index) else "")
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
        Modifier.size(MARK).background(if (isStart) palette.start else palette.stop, CircleShape),
        contentAlignment = Alignment.Center,
    ) {
        Text(
            if (isStart) "A" else letter,
            color = palette.stopLetter,
            style = MaterialTheme.typography.labelSmall,
            fontWeight = FontWeight.Bold,
        )
    }
}

// A card over the bottom of the map beside a panel or over a place's dial: the title across its width, running along
// its line rather than cut; under it what it tells.
@Composable
internal fun BottomCard(
    title: String,
    modifier: Modifier = Modifier,
    onOpen: (() -> Unit)? = null,
    spoken: String = title,
    details: @Composable RowScope.() -> Unit,
) {
    val open =
        if (onOpen != null) {
            Modifier.clickable(onClickLabel = stringResource(R.string.details), role = Role.Button, onClick = onOpen)
        } else {
            Modifier.keepTouches()
        }
    LanguageDirection {
        Column(
            modifier =
                modifier
                    .background(palette.panel.copy(alpha = MAP_CARD_ALPHA), RoundedCornerShape(MAP_CARD_CORNER))
                    .then(open)
                    .padding(start = 12.dp, end = 4.dp, top = 6.dp, bottom = 6.dp),
        ) {
            Title(title, if (spoken == title) Modifier else Modifier.said(spoken))
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(CARD_SPACING),
                content = details,
            )
        }
    }
}

// A touch on a panel over the map stays there, rather than reach the map under it.
internal fun Modifier.keepTouches() = pointerInput(Unit) {}

// A long name, the coordinates and what is under them run along their line, rather than cut: a second one makes the
// card too high.
@Composable
private fun Title(title: String, modifier: Modifier) {
    Text(
        title,
        // The watchOS footnote, 13 points.
        style = MaterialTheme.typography.labelSmall.ofItsWords(),
        maxLines = 1,
        overflow = TextOverflow.Ellipsis,
        modifier = Modifier.padding(end = 8.dp).marquee(title).then(modifier),
    )
}

@Composable
internal fun Subtitle(
    text: String,
    modifier: Modifier = Modifier,
    color: Color = MaterialTheme.colorScheme.onSurfaceVariant,
) {
    if (text.isEmpty()) return
    Text(
        text,
        modifier = Modifier.marquee(text).then(modifier),
        style = MaterialTheme.typography.bodyExtraSmall.ofItsWords(),
        color = color,
        maxLines = 1,
        overflow = TextOverflow.Ellipsis,
    )
}

internal const val MAP_CARD_ALPHA = 0.8f
internal val MAP_CARD_CORNER = 12.dp
private val MARK = 18.dp
private val CARD_SPACING = 2.dp
