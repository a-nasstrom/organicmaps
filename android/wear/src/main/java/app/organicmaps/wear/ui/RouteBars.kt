package app.organicmaps.wear.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.basicMarquee
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.CircularProgressIndicator
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.RouteType
import kotlin.math.roundToInt

/**
 * While the route is built, as PlanningPanel in the watchOS app: what is calculated, to where, and Cancel; the map
 * stays seen around it.
 */
@Composable
internal fun PlanningPanel(navigator: Navigator, modifier: Modifier = Modifier) {
    Column(
        modifier =
            modifier
                .background(Color.Black.copy(alpha = PANEL_ALPHA), RoundedCornerShape(PANEL_CORNER))
                .keepTouches()
                .padding(horizontal = 12.dp, vertical = 8.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(4.dp),
    ) {
        CircularProgressIndicator(modifier = Modifier.size(PROGRESS))
        Text(stringResource(R.string.watch_route_calculating), style = MaterialTheme.typography.labelSmall)
        navigator.destination?.name?.takeIf { it.isNotEmpty() }?.let {
            Text(
                it,
                style = MaterialTheme.typography.bodyExtraSmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                maxLines = 1,
                modifier = Modifier.basicMarquee(),
            )
        }
        Text(
            stringResource(R.string.cancel),
            style = MaterialTheme.typography.labelSmall,
            color = CANCEL_COLOR,
            textAlign = TextAlign.Center,
            modifier = Modifier.clickable(role = Role.Button, onClick = navigator::cancel).padding(6.dp),
        )
    }
}

/**
 * The planned route at the bottom of the map, as RoutePreview in the watchOS app: the cross cancels it; the capsule
 * with its length and climb (its time without heights) opens its overview. The start of guidance comes with W3.3.
 */
@Composable
internal fun RoutePreviewBar(navigator: Navigator, onOverview: () -> Unit, modifier: Modifier = Modifier) {
    val route = navigator.route ?: return
    val context = LocalContext.current
    val ascent = route.elevation?.ascent?.takeIf { it > 0 }
    val second =
        when {
            ascent != null -> "↗ " + PlaceTexts.altitudeValue(ascent)
            navigator.type == RouteType.RULER -> null
            else -> PlaceTexts.interval(context, (route.timeSeconds / SECONDS_PER_MINUTE).roundToInt())
        }
    Row(
        modifier = modifier,
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(6.dp),
    ) {
        Box(
            modifier =
                Modifier
                    .size(BUTTON)
                    .background(Color.Black.copy(alpha = PANEL_ALPHA), CircleShape)
                    .clickable(role = Role.Button, onClick = navigator::cancel),
            contentAlignment = Alignment.Center,
        ) {
            Icon(
                painterResource(R.drawable.ic_close),
                contentDescription = stringResource(R.string.cancel),
                tint = Color.White,
                modifier = Modifier.size(ICON),
            )
        }
        RouteCapsule(navigator, route.distanceMeters, second, onOverview)
    }
}

// The route's length with its way of travel, its climb or time under it; a tap opens the overview.
@Composable
private fun RouteCapsule(navigator: Navigator, distanceMeters: Double, second: String?, onOverview: () -> Unit) {
    Column(
        modifier =
            Modifier
                .background(Color.Black.copy(alpha = PANEL_ALPHA), RoundedCornerShape(PANEL_CORNER))
                .clickable(role = Role.Button, onClick = onOverview)
                .padding(horizontal = 14.dp, vertical = 4.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            Icon(painterResource(navigator.type.icon), contentDescription = null, modifier = Modifier.size(SMALL_ICON))
            Text(
                PlaceTexts.distance(distanceMeters),
                style = MaterialTheme.typography.labelMedium,
                fontWeight = FontWeight.SemiBold,
            )
        }
        second?.let {
            Text(
                it,
                style = MaterialTheme.typography.bodyExtraSmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
    }
}

private const val PANEL_ALPHA = 0.8f
private const val SECONDS_PER_MINUTE = 60.0
private val PANEL_CORNER = 18.dp
private val PROGRESS = 24.dp
private val BUTTON = 40.dp
private val ICON = 18.dp
private val SMALL_ICON = 16.dp

// The watchOS red of a cancel.
private val CANCEL_COLOR = Color(0xFFFF453A)
