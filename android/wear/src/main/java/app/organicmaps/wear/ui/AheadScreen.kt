package app.organicmaps.wear.ui

import androidx.compose.foundation.basicMarquee
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.FilledTonalButton
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.route.AheadKind
import app.organicmaps.wear.route.AheadPoint
import app.organicmaps.wear.route.Navigator
import kotlin.math.roundToInt

/**
 * All that lies ahead on the route, to the finish, as AheadScreen in the watchOS app: each with the way to it; a tap
 * shows it on the map.
 */
@Composable
internal fun AheadScreen(state: AppState, onShow: () -> Unit, onClose: () -> Unit) {
    val navigator = state.navigator
    LaunchedEffect(navigator.phase) { if (navigator.phase == Navigator.Phase.IDLE) onClose() }
    ListScreen(stringResource(R.string.watch_ahead)) {
        val guide = navigator.guide
        guide.ahead.upcoming(guide.passedMeters ?: 0.0).forEach { aheadRow(state, it, onShow) }
    }
}

/** A place ahead: its sign in its kind's color, its name or kind, the distance, the time and the climbing to it. */
internal fun ListRows.aheadRow(state: AppState, point: AheadPoint, onShow: () -> Unit) {
    row { modifier, transformation ->
        val context = LocalContext.current
        val title = point.title(context, routeName(state.navigator, point))
        val way = state.navigator.guide.wayTo(point)
        FilledTonalButton(
            onClick = {
                state.show(point, title)
                onShow()
            },
            modifier = modifier,
            transformation = transformation,
            icon = { Icon(painterResource(point.kind.icon), contentDescription = null) },
            label = { Marquee(title) },
            secondaryLabel =
                way?.let {
                    {
                        val parts =
                            listOfNotNull(
                                PlaceTexts.distance(it.meters),
                                PlaceTexts.interval(context, (it.seconds / SECONDS_PER_MINUTE).roundToInt()),
                                it.ascent.takeIf { ascent -> ascent >= 1 }?.let { "↗ " + PlaceTexts.altitudeValue(it) },
                            )
                        Text(parts.joinToString("  "), maxLines = 1, modifier = Modifier.basicMarquee())
                    }
                },
            colors = ButtonDefaults.filledTonalButtonColors(iconColor = aheadColor(point.kind)),
        )
    }
}

// A stop as the planning named it, the finish as the destination.
private fun routeName(navigator: Navigator, point: AheadPoint): String? = when (point.kind) {
    AheadKind.STOP ->
        navigator.stops
            .minByOrNull { (it.lat - point.lat) * (it.lat - point.lat) + (it.lon - point.lon) * (it.lon - point.lon) }
            ?.name

    AheadKind.FINISH -> navigator.destination?.name

    else -> null
}

/** The watchOS app's colors of the kinds. */
internal fun aheadColor(kind: AheadKind): Color = when (kind) {
    AheadKind.WATER -> Color(0xFF64D2FF)
    AheadKind.TOILETS -> Color(0xFF0A84FF)
    AheadKind.SHELTER, AheadKind.HUT -> Color(0xFFAC8E68)
    AheadKind.VIEWPOINT -> Color(0xFFBF5AF2)
    AheadKind.PEAK, AheadKind.STOP -> Color(0xFFFF9F0A)
    AheadKind.MARK -> Color(0xFFFF453A)
    AheadKind.FINISH -> Color(0xFF30D158)
}

private const val SECONDS_PER_MINUTE = 60.0
