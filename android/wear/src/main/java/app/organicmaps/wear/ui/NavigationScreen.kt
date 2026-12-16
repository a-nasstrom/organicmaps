package app.organicmaps.wear.ui

import android.text.format.DateFormat
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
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
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.AlertDialog
import androidx.wear.compose.material3.AlertDialogDefaults
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.FilledTonalButton
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.ListSubHeader
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.core.RouterNative
import app.organicmaps.wear.route.NavigationState
import app.organicmaps.wear.route.Navigator
import java.util.Date
import kotlin.math.roundToInt

/**
 * The navigation behind the map, as NavigationStatsScreen in the watchOS app without the workout's metrics (W4): what
 * is left of the route, the arrival and the time to the sunset, the stop of the navigation, what matters most
 * ahead, the heights with the position on them. Closed when the navigation ends.
 */
@Composable
internal fun NavigationScreen(state: AppState, onAhead: () -> Unit, onMap: () -> Unit) {
    val navigator = state.navigator
    var isAsking by remember { mutableStateOf(false) }
    var isAskingBack by remember { mutableStateOf(false) }
    LaunchedEffect(navigator.phase) { if (navigator.phase == Navigator.Phase.IDLE) onMap() }
    ListScreen(navigator.destination?.name.orEmpty()) {
        navigator.guide.state?.let { now -> plain { Tiles(state, now) } }
        row { modifier, transformation ->
            FilledTonalButton(
                onClick = { if (state.settings.stopConfirmation) isAsking = true else navigator.cancel() },
                modifier = modifier,
                transformation = transformation,
                icon = { Icon(painterResource(R.drawable.ic_close), contentDescription = null) },
                label = { Marquee(stringResource(R.string.navigation_stop_button)) },
                colors = ButtonDefaults.filledTonalButtonColors(contentColor = STOP_RED, iconColor = STOP_RED),
            )
        }
        if (navigator.canGoBackToStart) backToStartRow { isAskingBack = true }
        aheadPart(state, onAhead, onMap)
        navigator.route?.elevation?.let { elevation ->
            plain {
                val left = navigator.guide.state?.takeIf { !it.isOnApproach }?.metersLeft
                ElevationChart(elevation, navigator.type, passedMeters = left?.let { elevation.length - it })
            }
        }
    }
    AlertDialog(
        visible = isAsking,
        onDismissRequest = { isAsking = false },
        title = {
            Marquee(
                stringResource(R.string.watch_stop_navigation_question),
                style = MaterialTheme.typography.titleSmall,
            )
        },
        confirmButton = {
            AlertDialogDefaults.ConfirmButton(onClick = {
                isAsking = false
                navigator.cancel()
            })
        },
        dismissButton = { AlertDialogDefaults.DismissButton(onClick = { isAsking = false }) },
    )
    val startName = stringResource(R.string.watch_start_point)
    BackDialog(isAskingBack, onDismiss = { isAskingBack = false }) { isSameWay ->
        isAskingBack = false
        onMap()
        navigator.backToStart(isSameWay, startName)
    }
}

private fun ListRows.backToStartRow(onClick: () -> Unit) {
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = onClick,
            modifier = modifier,
            transformation = transformation,
            icon = { Icon(painterResource(R.drawable.ic_back_to_start), contentDescription = null) },
            label = { Marquee(stringResource(R.string.watch_back_to_start)) },
            colors = ButtonDefaults.filledTonalButtonColors(iconColor = AHEAD_GREEN),
        )
    }
}

// The same way back or the shortest one, as the Compass app's Backtrack on watchOS.
@Composable
private fun BackDialog(visible: Boolean, onDismiss: () -> Unit, onBack: (isSameWay: Boolean) -> Unit) {
    AlertDialog(
        visible = visible,
        onDismissRequest = onDismiss,
        title = { Marquee(stringResource(R.string.watch_back_to_start)) },
    ) {
        for ((label, isSameWay) in listOf(
            R.string.watch_back_same_way to true,
            R.string.watch_back_by_route to false,
        )) {
            item {
                FilledTonalButton(
                    onClick = { onBack(isSameWay) },
                    modifier = Modifier.fillMaxWidth(),
                    label = { Marquee(stringResource(label)) },
                )
            }
        }
    }
}

// What matters most on the way; the title opens it all.
private fun ListRows.aheadPart(state: AppState, onAhead: () -> Unit, onMap: () -> Unit) {
    val guide = state.navigator.guide
    val highlights = guide.ahead.highlights(guide.passedMeters ?: 0.0)
    if (highlights.isEmpty()) return
    row { modifier, transformation ->
        ListSubHeader(
            modifier = modifier.clickable(role = Role.Button, onClick = onAhead),
            transformation = transformation,
        ) {
            Marquee(stringResource(R.string.watch_ahead) + "  ›", color = AHEAD_GREEN)
        }
    }
    highlights.forEach { aheadRow(state, it, onMap) }
}

@Composable
private fun Tiles(state: AppState, now: NavigationState) {
    val context = LocalContext.current
    val millis = System.currentTimeMillis()
    val arrival = DateFormat.getTimeFormat(context).format(Date(millis + (now.secondsLeft * MS_PER_S).toLong()))
    Column(
        modifier = Modifier.fillMaxWidth().padding(horizontal = 2.dp, vertical = 2.dp),
        verticalArrangement = Arrangement.spacedBy(4.dp),
    ) {
        Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            val distanceTitle = if (now.isOnApproach) R.string.watch_to_start else R.string.watch_distance_left
            Tile(distanceTitle, PlaceTexts.distance(now.metersLeft), Modifier.weight(1f))
            Tile(
                R.string.watch_time_left,
                PlaceTexts.interval(context, (now.secondsLeft / SECONDS_PER_MINUTE).roundToInt()),
                Modifier.weight(1f),
            )
        }
        Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            Tile(R.string.watch_arrival, arrival, Modifier.weight(1f))
            Tile(R.string.watch_time_to_sunset, sunsetIn(state, millis), Modifier.weight(1f))
        }
    }
}

// The time to the sunset where the user is; a dash when the sun is down or does not set.
@Composable
private fun sunsetIn(state: AppState, millis: Long): String {
    val (lat, lon) = state.model.myPosition() ?: return NOTHING
    val now = millis / MS_PER_S.toLong()
    val sunset = RouterNative.nativeArrivalLight(lat, lon, now, now)[1]
    if (sunset <= now) return NOTHING
    return PlaceTexts.interval(LocalContext.current, ((sunset - now) / SECONDS_PER_MINUTE).roundToInt())
}

@Composable
private fun Tile(title: Int, value: String, modifier: Modifier) {
    Column(
        modifier =
            modifier
                .background(Color.White.copy(alpha = TILE_ALPHA), RoundedCornerShape(TILE_CORNER))
                .padding(horizontal = 8.dp, vertical = 6.dp),
    ) {
        Marquee(stringResource(title), style = MaterialTheme.typography.bodyExtraSmall, color = MUTED)
        Marquee(value, style = MaterialTheme.typography.labelMedium, color = Color.White)
    }
}

/** "You have arrived!" with the way done, until the workout's summary comes with W4. */
@Composable
internal fun ArrivalDialog(navigator: Navigator) {
    val context = LocalContext.current
    val arrival = navigator.arrival
    AlertDialog(
        visible = arrival != null,
        onDismissRequest = { navigator.arrival = null },
        icon = { Icon(painterResource(R.drawable.ic_route_finish), contentDescription = null) },
        title = { Marquee(stringResource(R.string.trip_finished), style = MaterialTheme.typography.titleSmall) },
        text = {
            arrival?.let {
                val way =
                    PlaceTexts.distance(it.meters) + SEPARATOR +
                        PlaceTexts.interval(context, (it.seconds / SECONDS_PER_MINUTE).roundToInt())
                Column(horizontalAlignment = Alignment.CenterHorizontally) {
                    listOf(it.name, way).filter(String::isNotEmpty).forEach { line -> Marquee(line) }
                }
            }
        },
        edgeButton = {
            AlertDialogDefaults.EdgeButton(onClick = { navigator.arrival = null }) {
                Text(stringResource(R.string.ok))
            }
        },
    )
}

private const val NOTHING = "–"
private const val SECONDS_PER_MINUTE = 60.0
private const val MS_PER_S = 1000.0
private const val TILE_ALPHA = 0.12f
private val TILE_CORNER = 16.dp
private val MUTED = Color.White.copy(alpha = 0.7f)
private val STOP_RED = Color(0xFFFF453A)
private val AHEAD_GREEN = Color(0xFF30D158)
