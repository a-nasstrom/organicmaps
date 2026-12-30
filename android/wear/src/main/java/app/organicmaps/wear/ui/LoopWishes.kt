package app.organicmaps.wear.ui

import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.size
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.FilledTonalButton
import androidx.wear.compose.material3.Icon
import app.organicmaps.wear.R
import app.organicmaps.wear.route.LoopClimb
import app.organicmaps.wear.route.LoopEnds
import app.organicmaps.wear.route.LoopSettings
import app.organicmaps.wear.route.LoopSurface
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.RouteEnd
import app.organicmaps.wear.route.loopEnds
import app.organicmaps.wear.route.wantedEnd

/** What is wished of a round trip: each chosen in a list of its own, kept for the next time. */
internal enum class LoopWish(val title: Int) {
    SURFACE(R.string.watch_loop_surface),
    CLIMB(R.string.watch_loop_climb),
    DIRECTION(R.string.watch_loop_direction),
    ;

    /** The rows of its list. */
    val choices: List<LoopChoice>
        get() =
            when (this) {
                SURFACE -> LoopSurface.entries.map(LoopChoice::Surface)
                CLIMB -> LoopClimb.entries.map(LoopChoice::Climb)
                DIRECTION -> (ANY_SIDE..DIRECTIONS.lastIndex).map(LoopChoice::Side) + LoopChoice.Towards
            }

    /** A point to go towards comes before the side. */
    fun chosen(settings: LoopSettings, ends: LoopEnds): LoopChoice = when (this) {
        SURFACE -> LoopChoice.Surface(settings.surface)
        CLIMB -> LoopChoice.Climb(settings.climb)
        DIRECTION -> if (ends.towards != null) LoopChoice.Towards else LoopChoice.Side(settings.side)
    }
}

/** A row of a wish's list. */
internal sealed interface LoopChoice {
    val title: Int
    val icon: Int
    val isAny: Boolean

    /** Of the button and the row of the wish: any climb and any side have the sign of what they are about. */
    val wishIcon: Int get() = icon
    val degrees: Float get() = 0f

    data class Surface(val surface: LoopSurface) : LoopChoice {
        override val isAny get() = surface == LoopSurface.ANY
        override val title get() =
            when (surface) {
                LoopSurface.ANY -> R.string.watch_loop_surface_any
                LoopSurface.TRAILS -> R.string.watch_loop_surface_trails
                LoopSurface.PAVED -> R.string.watch_loop_surface_paved
            }
        override val icon get() =
            when (surface) {
                LoopSurface.ANY -> R.drawable.ic_by_points
                LoopSurface.TRAILS -> R.drawable.ic_tree
                LoopSurface.PAVED -> R.drawable.ic_road
            }
    }

    data class Climb(val climb: LoopClimb) : LoopChoice {
        override val isAny get() = climb == LoopClimb.ANY
        override val title get() =
            when (climb) {
                LoopClimb.ANY -> R.string.watch_loop_climb_any
                LoopClimb.FLATTER -> R.string.watch_loop_climb_flatter
                LoopClimb.HILLY -> R.string.watch_loop_climb_hilly
            }
        override val icon get() =
            when (climb) {
                LoopClimb.ANY -> R.drawable.ic_by_points
                LoopClimb.FLATTER -> R.drawable.ic_flat
                LoopClimb.HILLY -> R.drawable.ic_mountains
            }
        override val wishIcon get() = if (isAny) R.drawable.ic_mountains else icon
    }

    /** An eighth of the compass, or [ANY_SIDE]. */
    data class Side(val side: Int) : LoopChoice {
        override val isAny get() = side < 0
        override val title get() = if (isAny) R.string.watch_direction_any else DIRECTIONS[side]
        override val icon get() = if (isAny) R.drawable.ic_by_points else R.drawable.ic_way_arrow
        override val wishIcon get() = R.drawable.ic_way_arrow
        override val degrees get() = side.coerceAtLeast(0) * EIGHTH_TURN
    }

    /** A point on the map. */
    data object Towards : LoopChoice {
        override val isAny get() = false
        override val title get() = R.string.watch_loop_towards
        override val icon get() = R.drawable.ic_place
    }
}

/** What is chosen in words: of a point its name. */
@Composable
internal fun LoopChoice.value(ends: LoopEnds): String {
    val towards = ends.towards.takeIf { this == LoopChoice.Towards } ?: return stringResource(title)
    return towards.nameOfPlace()
}

@Composable
internal fun Navigator.Point.nameOfPlace() = name.ifEmpty { stringResource(R.string.core_placepage_unknown_place) }

/** The list of a [wish]: a tap chooses and leads [back], a point to go towards is chosen on the [map]. */
@Composable
internal fun LoopWishScreen(state: AppState, wish: LoopWish, back: () -> Unit, map: () -> Unit) {
    val context = LocalContext.current
    val navigator = state.navigator
    val chosen = wish.chosen(LoopSettings.load(context), navigator.loopEnds)
    ListScreen(stringResource(wish.title)) {
        for (choice in wish.choices) {
            choiceRow(choice, isChosen = choice == chosen) {
                if (choice == LoopChoice.Towards) {
                    navigator.wantedEnd = RouteEnd.LOOP_TOWARDS
                    return@choiceRow map()
                }
                if (choice is LoopChoice.Side) navigator.loopEnds = navigator.loopEnds.copy(towards = null)
                LoopSettings.load(context).with(choice).save(context)
                back()
            }
        }
    }
}

internal fun LoopSettings.with(choice: LoopChoice): LoopSettings = when (choice) {
    is LoopChoice.Surface -> copy(surface = choice.surface)
    is LoopChoice.Climb -> copy(climb = choice.climb)
    is LoopChoice.Side -> copy(side = choice.side)
    LoopChoice.Towards -> this
}

private fun ListRows.choiceRow(choice: LoopChoice, isChosen: Boolean, onClick: () -> Unit) {
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = onClick,
            modifier = modifier.semantics { if (isChosen) selected = true },
            transformation = transformation,
            icon = { Icon(painterResource(choice.icon), null, Modifier.rotate(choice.degrees)) },
            label = {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Marquee(stringResource(choice.title), Modifier.weight(1f))
                    if (isChosen) {
                        Icon(painterResource(R.drawable.ic_check), null, Modifier.size(CHECK), palette.good)
                    }
                }
            },
        )
    }
}

private const val ANY_SIDE = -1
private const val EIGHTH_TURN = 45f
private val CHECK = 16.dp
