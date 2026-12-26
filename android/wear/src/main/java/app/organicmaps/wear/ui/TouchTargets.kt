package app.organicmaps.wear.ui

import android.util.DisplayMetrics
import androidx.compose.foundation.LocalIndication
import androidx.compose.foundation.clickable
import androidx.compose.foundation.indication
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.wrapContentHeight
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Shape
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalViewConfiguration
import androidx.compose.ui.platform.ViewConfiguration
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.unit.Density
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.DpSize
import androidx.compose.ui.unit.dp

// The dp of the watch, not of the screens drawn smaller on a small one (ScaledToWatch): a finger is not smaller there.
// The text is.
@Composable
internal fun watchDensity(): Density {
    val scaled = LocalDensity.current
    val density = realDensity()
    return Density(density, scaled.fontScale * scaled.density / density)
}

@Composable
private fun realDensity(): Float = LocalConfiguration.current.densityDpi / DisplayMetrics.DENSITY_DEFAULT.toFloat()

/** What a finger needs (Wear app quality, WO-V2), 48 dp of the watch, in the dp of the screens' own scale. */
@Composable
internal fun touchTarget(): Dp = TARGET.ofWatch()

/** These dp of the watch, as those of its configuration, in the dp of the screens' own scale. */
@Composable
internal fun Dp.ofWatch(): Dp = this * (realDensity() / LocalDensity.current.density)

/**
 * The content in this density. Compose lets a finger press what is drawn smaller all over 48 dp around it, but dp of
 * the density: of the watch here, [wanted] for more. Not over the map, a view that takes the touches beside a button.
 */
@Composable
internal fun InDensity(density: Density, wanted: Dp = TARGET, content: @Composable () -> Unit) {
    val system = LocalViewConfiguration.current
    val target = wanted * (realDensity() / density.density)
    val configuration =
        remember(system, target) {
            object : ViewConfiguration by system {
                override val minimumTouchTargetSize = DpSize(target, target)
            }
        }
    CompositionLocalProvider(
        LocalDensity provides density,
        LocalViewConfiguration provides configuration,
        content = content,
    )
}

/** A bar over the map, drawn in the [shape] by what follows: pressed above it too, where it is lower than a finger. */
@Composable
internal fun Modifier.barTarget(shape: Shape, label: Int, isEnabled: Boolean = true, onClick: () -> Unit): Modifier {
    val presses = remember { MutableInteractionSource() }
    return heightIn(min = touchTarget())
        .clickable(presses, indication = null, isEnabled, stringResource(label), Role.Button, onClick)
        .wrapContentHeight(Alignment.Bottom)
        .clip(shape)
        .indication(presses, LocalIndication.current)
}

private val TARGET = 48.dp
