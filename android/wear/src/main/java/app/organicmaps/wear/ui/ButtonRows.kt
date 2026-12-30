package app.organicmaps.wear.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.MaterialTheme
import app.organicmaps.wear.route.RouteType

/** A small round button of a row in a list, its [target] its share of the row; without an [icon], the spinner. */
@Composable
internal fun RowScope.ActionCircle(
    icon: Int?,
    name: String,
    look: RoundLook = RoundLook(),
    target: Dp = touchTarget(),
    onClick: () -> Unit,
) {
    val main = look.main
    val sign = look.sign
    val fill =
        when {
            look.fill == RoundLook.Fill.GOOD -> palette.goodSurface
            sign?.isChosen == true -> palette.action.copy(alpha = CHOSEN_ALPHA)
            else -> palette.primaryText.copy(alpha = ACTION_ALPHA)
        }
    val tint =
        when (sign?.isChosen) {
            null -> palette.primaryText
            true -> palette.action
            false -> palette.primaryText.copy(alpha = ANY_ALPHA)
        }
    Box(
        (main?.modifier ?: Modifier)
            // Narrower where all four are not as wide as a finger needs: the round rim is beside them.
            .weight(1f, fill = false)
            .size(target)
            .clickable(look.isEnabled, role = Role.Button, onClick = onClick)
            .semantics {
                contentDescription = name
                sign?.let { stateDescription = it.choice }
            },
        contentAlignment = Alignment.Center,
    ) {
        val shade = if (look.isEnabled) Modifier else Modifier.alpha(DISABLED_ALPHA)
        Box(shade.size(ACTION_CIRCLE).background(fill, CircleShape), Alignment.Center) {
            val face =
                @Composable {
                    if (icon == null) {
                        Waiting(Modifier.size(ACTION_CIRCLE_ICON))
                    } else {
                        val turned = Modifier.size(ACTION_CIRCLE_ICON).rotate(sign?.degrees ?: 0f)
                        Icon(painterResource(icon), null, turned, tint)
                    }
                }
            if (main == null) face() else main.Hint(face)
        }
    }
}

/**
 * A row of circles as low as they are drawn, for the bottom of a small round screen, where a higher one is drawn
 * smaller. Compose lets a finger press them all over 48 dp still, to the nearest of them.
 */
@Composable
internal fun LowCircles(content: @Composable RowScope.() -> Unit) {
    Box(Modifier.fillMaxWidth(), Alignment.Center) {
        Row(
            Modifier.width(LOW_WIDTH).height(ACTION_CIRCLE).withinScreen(corner = ACTION_CIRCLE / 2),
            Arrangement.spacedBy(CIRCLES_GAP, Alignment.CenterHorizontally),
            Alignment.CenterVertically,
            content,
        )
    }
}

/** The ways of travel to choose from, the one [chosen] highlighted. */
@Composable
internal fun TypePicker(types: List<RouteType>, chosen: RouteType, onChoose: (RouteType) -> Unit) {
    Row(
        modifier =
            Modifier
                .fillMaxWidth()
                .padding(horizontal = 8.dp)
                .background(palette.primaryText.copy(alpha = PICKER_ALPHA), CircleShape)
                .padding(3.dp),
        horizontalArrangement = Arrangement.SpaceEvenly,
    ) {
        types.forEach { type ->
            val selected = type == chosen
            Box(
                modifier =
                    Modifier
                        .weight(1f)
                        .height(TYPE_HEIGHT)
                        .background(
                            if (selected) palette.primaryText.copy(alpha = SELECTED_ALPHA) else Color.Transparent,
                            CircleShape,
                        )
                        .selectable(selected, role = Role.RadioButton) { onChoose(type) },
                contentAlignment = Alignment.Center,
            ) {
                // Its name read aloud, as on watchOS: the icons had none.
                Icon(
                    painterResource(type.icon),
                    contentDescription = stringResource(type.title),
                    tint = if (selected) palette.action else MaterialTheme.colorScheme.onSurfaceVariant,
                    modifier = Modifier.size(TYPE_ICON),
                )
            }
        }
    }
}

private const val ACTION_ALPHA = 0.16f
private const val CHOSEN_ALPHA = 0.3f
private const val ANY_ALPHA = 0.7f
private const val DISABLED_ALPHA = 0.4f
private const val PICKER_ALPHA = 0.08f
private const val SELECTED_ALPHA = 0.2f
internal val ACTION_CIRCLE = 36.dp
private val CIRCLES_GAP = 5.dp

// Of four.
private val LOW_WIDTH = ACTION_CIRCLE * 4 + CIRCLES_GAP * 3
private val ACTION_CIRCLE_ICON = 18.dp
private val TYPE_HEIGHT = 48.dp
private val TYPE_ICON = 20.dp
