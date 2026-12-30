package app.organicmaps.wear.ui

import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.staticCompositionLocalOf

/** How many dialogs are over the whole of the screen, by [CoversMap]: the map rests behind them. */
internal class MapCover(private val onChange: (isCovered: Boolean) -> Unit) {
    private var count = 0

    fun add() {
        count++
        if (count == 1) onChange(true)
    }

    fun remove() {
        count--
        if (count == 0) onChange(false)
    }
}

/** The app's one, given by [WearApp]. */
internal val LocalMapCover = staticCompositionLocalOf { MapCover {} }

/** In what covers the whole screen while it is there: every [ScaledDialog] has it. */
@Composable
internal fun CoversMap() {
    val cover = LocalMapCover.current
    DisposableEffect(cover) {
        cover.add()
        onDispose(cover::remove)
    }
}
