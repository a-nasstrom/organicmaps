package app.organicmaps.wear.ui

import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.State
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.wear.compose.foundation.lazy.TransformingLazyColumnState
import androidx.wear.compose.material3.onehandedgesture.OneHandedGestureAction
import androidx.wear.compose.material3.onehandedgesture.OneHandedGestureClickIndicator
import androidx.wear.compose.material3.onehandedgesture.OneHandedGestureClickIndicatorState
import androidx.wear.compose.material3.onehandedgesture.OneHandedGestureConfiguration
import androidx.wear.compose.material3.onehandedgesture.OneHandedGestureDefaults
import androidx.wear.compose.material3.onehandedgesture.OneHandedGestureIndicatorSize
import androidx.wear.compose.material3.onehandedgesture.OneHandedGesturePriority
import androidx.wear.compose.material3.onehandedgesture.oneHandedGesture
import androidx.wear.compose.material3.onehandedgesture.rememberOneHandedGestureConfiguration
import kotlinx.coroutines.launch

/** The main actions of what is on the screen, the topmost last, for the watch's extra button. Main thread. */
internal class MainActions {
    private val shown = ArrayList<() -> Unit>()

    fun add(action: () -> Unit) {
        shown.add(action)
    }

    fun remove(action: () -> Unit) {
        shown.remove(action)
    }

    /** False when the screen has none. */
    fun perform(): Boolean {
        val action = shown.lastOrNull() ?: return false
        action()
        return true
    }
}

internal val LocalMainActions = staticCompositionLocalOf { MainActions() }

/**
 * The screen's one main action without a touch, as Double Tap in the watchOS app: the double pinch on watches with
 * gestures (Wear OS 7) and the watch's extra button on those that have one. Its button wears [modifier] and, where
 * there is an icon to swap, the system's [Hint] of the gesture.
 */
internal class MainAction(
    val modifier: Modifier,
    private val configuration: OneHandedGestureConfiguration,
    private val hint: GestureHint,
) {
    @Composable
    fun Hint(content: @Composable () -> Unit) {
        DisposableEffect(hint) {
            hint.isOnScreen = true
            onDispose { hint.isOnScreen = false }
        }
        // The map's buttons are small.
        OneHandedGestureClickIndicator(
            configuration,
            hint.indicator,
            gestureIndicatorSize = OneHandedGestureIndicatorSize.Small,
        ) { content() }
    }
}

/** The system's hint: shown without its place on the screen it throws (androidx.wear.compose 1.7.2). */
internal class GestureHint {
    val indicator = OneHandedGestureClickIndicatorState()
    var isOnScreen = false

    suspend fun show() {
        if (isOnScreen) indicator.showIndicator()
    }
}

/** A list without a main action in sight goes on by the same gesture, as the lists of watchOS. */
@Composable
internal fun Modifier.scrolledByGesture(list: TransformingLazyColumnState): Modifier = oneHandedGesture(
    rememberOneHandedGestureConfiguration(
        OneHandedGestureAction.Primary,
        priority = OneHandedGesturePriority.Scrollable,
    ),
    onGestureLabel = null,
    onGesture = { OneHandedGestureDefaults.scrollDown(list) },
)

/** `label` tells it to a screen reader, a string resource. */
@Composable
internal fun rememberMainAction(label: Int, onAction: () -> Unit): MainAction {
    val actions = LocalMainActions.current
    val latest: State<() -> Unit> = rememberUpdatedState(onAction)
    DisposableEffect(actions) {
        val action = { latest.value() }
        actions.add(action)
        onDispose { actions.remove(action) }
    }
    val scope = rememberCoroutineScope()
    val hint = remember { GestureHint() }
    val configuration =
        rememberOneHandedGestureConfiguration(
            OneHandedGestureAction.Primary,
            priority = OneHandedGesturePriority.Clickable,
        )
    return MainAction(
        Modifier.oneHandedGesture(
            configuration,
            onGestureLabel = stringResource(label),
            onGestureAvailable = { scope.launch { hint.show() } },
            onGesture = { latest.value() },
        ),
        configuration,
        hint,
    )
}
