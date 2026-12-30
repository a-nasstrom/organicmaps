package app.organicmaps.wear.ui

import androidx.compose.foundation.Canvas
import androidx.compose.runtime.Composable
import androidx.compose.runtime.compositionLocalOf
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.unit.Dp
import androidx.wear.compose.material3.CircularProgressIndicator
import androidx.wear.compose.material3.CircularProgressIndicatorDefaults
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.ProgressIndicatorColors
import androidx.wear.compose.material3.ProgressIndicatorDefaults
import androidx.wear.compose.material3.drawCircularProgressIndicator
import app.organicmaps.wear.R

/**
 * Whether what moves on and on may: a running line, a turning ring. Not with the system's animations reduced, nor under
 * the dimmed screen, where the watch would draw it unseen.
 */
internal val LocalMovesOn = compositionLocalOf { true }

/** Something is waited for: a turning ring. Still, the system's is an empty track; an hourglass then. */
@Composable
internal fun Waiting(
    modifier: Modifier = Modifier,
    strokeWidth: Dp = CircularProgressIndicatorDefaults.IndeterminateStrokeWidth,
) {
    if (LocalMovesOn.current) {
        CircularProgressIndicator(modifier, strokeWidth = strokeWidth)
    } else {
        Icon(
            painterResource(R.drawable.ic_waiting),
            contentDescription = null,
            modifier,
            tint = MaterialTheme.colorScheme.primary,
        )
    }
}

/**
 * The system's ring at its share, still: by itself it glides to each new one, and a download tells them faster than
 * that, so that the ring stood empty until its end. What is told of it is told in words beside it.
 */
@Composable
internal fun ProgressRing(
    progress: Float,
    modifier: Modifier,
    strokeWidth: Dp,
    colors: ProgressIndicatorColors = ProgressIndicatorDefaults.colors(),
) {
    Canvas(modifier) { drawCircularProgressIndicator(progress, colors, strokeWidth) }
}
