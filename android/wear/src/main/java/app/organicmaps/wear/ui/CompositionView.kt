package app.organicmaps.wear.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.core.WearStrings
import app.organicmaps.wear.route.Composition
import kotlin.math.roundToInt

/**
 * The surfaces and the kinds of ways of a route, each in one bar of their shares with a short legend under it
 * (CompositionView in the watchOS app); the legend goes on in its line while it fits, not a line for each.
 */
@Composable
internal fun CompositionView(composition: Composition) {
    Column(
        modifier = Modifier.fillMaxWidth().padding(horizontal = 10.dp, vertical = 8.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        Shares(stringResource(R.string.watch_loop_surface), shares(composition.surfaceMeters), SURFACE_COLORS) {
            stringResource(SURFACES[it])
        }
        Shares(stringResource(R.string.watch_road_types), shares(composition.wayMeters), WAY_COLORS) {
            WAY_TYPES.getOrNull(it)?.let(WearStrings::localizedType) ?: stringResource(R.string.watch_way_other)
        }
    }
}

/** The indices of the parts with their shares, 0 to 1, the largest first; those under a percent are left out. */
internal fun shares(meters: List<Double>): List<Pair<Int, Double>> {
    val total = meters.sum()
    if (total <= 0) return emptyList()
    return meters
        .mapIndexed { index, part -> index to part / total }
        .filter { it.second >= MIN_SHARE }
        .sortedByDescending { it.second }
}

@Composable
private fun Shares(
    title: String,
    shares: List<Pair<Int, Double>>,
    colors: List<Color>,
    name: @Composable (Int) -> String,
) {
    if (shares.isEmpty()) return
    Column(verticalArrangement = Arrangement.spacedBy(5.dp)) {
        Marquee(title, Modifier.withinScreen(), MaterialTheme.typography.labelSmall)
        Row(
            modifier = Modifier.fillMaxWidth().withinScreen().height(BAR_HEIGHT).clip(CircleShape),
            horizontalArrangement = Arrangement.spacedBy(2.dp),
        ) {
            for ((index, share) in shares) {
                Box(Modifier.weight(share.toFloat()).fillMaxHeight().background(colors[index]))
            }
        }
        FlowRow(Modifier.withinScreen(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            for ((index, share) in shares) {
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(4.dp),
                ) {
                    Box(Modifier.size(DOT).background(colors[index], CircleShape))
                    val part = "${name(index)} ${(share * PERCENT).roundToInt()}%"
                    Text(
                        part,
                        style = MaterialTheme.typography.bodyExtraSmall.ofItsWords(),
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                        modifier = Modifier.marquee(part),
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                }
            }
        }
    }
}

private const val MIN_SHARE = 0.01
private const val PERCENT = 100
private val BAR_HEIGHT = 10.dp
private val DOT = 8.dp

// wearable::RouteComposition::Surface, from the smooth to the rough, in the watchOS app's colors.
private val SURFACES =
    listOf(
        R.string.watch_surface_paved_good,
        R.string.watch_surface_paved_bad,
        R.string.watch_surface_unpaved_good,
        R.string.watch_surface_unpaved_bad,
    )
private val GRAY = Color(0xFF8E8E93)
private val BROWN = Color(0xFFAC8E68)
private val SURFACE_COLORS = listOf(GRAY, Color(0xFFFFD60A), Color(0xFFFF9F0A), BROWN)

// wearable::RouteComposition::Way as the map's types name them; Other, the last, has its own string.
private val WAY_TYPES =
    listOf(
        "highway-tertiary",
        "highway-residential",
        "highway-footway",
        "highway-cycleway",
        "highway-track",
        "highway-path",
    )

// The watchOS app's but for the footways, whose pink is too near the red of the roads beside it.
private val WAY_COLORS =
    listOf(Color(0xFFFF453A), Color.White, Color(0xFF0A84FF), Color(0xFFBF5AF2), BROWN, Color(0xFF30D158), GRAY)
