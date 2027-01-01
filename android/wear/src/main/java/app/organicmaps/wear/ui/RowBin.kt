package app.organicmaps.wear.ui

import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.snapshotFlow
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.CompositingStrategy
import androidx.compose.ui.graphics.GraphicsLayerScope
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.CustomAccessibilityAction
import androidx.compose.ui.semantics.customActions
import androidx.compose.ui.semantics.semantics
import androidx.wear.compose.foundation.lazy.TransformingLazyColumnItemScope
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.RevealState
import androidx.wear.compose.material3.RevealValue
import androidx.wear.compose.material3.SurfaceTransformation
import androidx.wear.compose.material3.SwipeToReveal
import androidx.wear.compose.material3.Text
import androidx.wear.compose.material3.lazy.TransformationSpec
import androidx.wear.compose.material3.lazy.transformedHeight
import app.organicmaps.wear.R
import kotlinx.coroutines.flow.filter
import kotlinx.coroutines.launch

/**
 * The red bin behind a row, shown by a swipe to the left, as on the Apple Watch: what [onPress] of it does, and
 * [onFullSwipe], which is easy to do unmeant and so never deletes by itself. To the left in every language, as the
 * library has it: a swipe to the right is the system's way back in every language too.
 */
internal class RowBin private constructor(val onPress: () -> Unit, val onFullSwipe: () -> Unit) {
    companion object {
        /** Of what is saved: asked first either way. */
        fun ofSaved(ask: () -> Unit) = RowBin(ask, ask)

        /** Of a point of the planned route, only in the plan: gone at once; a full swipe is a tap on the row. */
        fun ofPlanned(remove: () -> Unit, open: () -> Unit) = RowBin(remove, open)
    }
}

/**
 * A row with its [bin] behind it. The library covers a row as another one is opened; here also as the list scrolls and
 * after the bin has done its work, for the row to be as it was when the question is cancelled.
 */
@Composable
internal fun TransformingLazyColumnItemScope.RowWithBin(
    bin: RowBin,
    spec: TransformationSpec,
    isScrolling: () -> Boolean,
    content: @Composable (Modifier, SurfaceTransformation) -> Unit,
) {
    val state = remember { RevealState(RevealValue.Covered) }
    val scope = rememberCoroutineScope()
    val movesOn = LocalMovesOn.current
    val cover: suspend () -> Unit = {
        if (movesOn) state.animateTo(RevealValue.Covered) else state.snapTo(RevealValue.Covered)
    }
    LaunchedEffect(state, movesOn) {
        snapshotFlow { isScrolling() && state.currentValue != RevealValue.Covered }.filter { it }.collect { cover() }
    }
    val perform = { action: () -> Unit ->
        action()
        scope.launch { cover() }
        Unit
    }
    val whole = SurfaceTransformation(spec)
    val inner = remember(whole) { WithinWhole(whole) }
    val delete = stringResource(R.string.delete)
    SwipeToReveal(
        primaryAction = {
            PrimaryActionButton(
                onClick = { perform(bin.onPress) },
                icon = { Icon(painterResource(R.drawable.ic_delete), contentDescription = delete) },
                text = { Text(delete) },
                containerColor = palette.danger,
                contentColor = palette.primaryText,
            )
        },
        onSwipePrimaryAction = { perform(bin.onFullSwipe) },
        // The row and its bin shrink toward the rim as one.
        modifier =
            Modifier.fillMaxWidth().transformedHeight(this, spec).graphicsLayer {
                with(whole) { applyContainerTransformation() }
                compositingStrategy = CompositingStrategy.ModulateAlpha
            },
        revealState = state,
    ) {
        val actions = listOf(CustomAccessibilityAction(delete) { true.also { bin.onPress() } })
        content(Modifier.fillMaxWidth().semantics { customActions = actions }, inner)
    }
}

/** Of a row inside of what is transformed as a whole: only its surface and what is on it. */
private class WithinWhole(private val whole: SurfaceTransformation) : SurfaceTransformation by whole {
    override fun GraphicsLayerScope.applyContainerTransformation() = Unit
}
