package app.organicmaps.wear.ui

import androidx.compose.runtime.Composable
import androidx.compose.runtime.ReadOnlyComposable
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.wear.compose.material3.ButtonColors
import androidx.wear.compose.material3.ButtonDefaults
import app.organicmaps.wear.map.Palette

/** The colors of the view shown, given by [WearApp]. */
internal val LocalPalette = staticCompositionLocalOf<Palette> { error("No palette is given") }

internal val palette: Palette
    @Composable
    @ReadOnlyComposable
    get() = LocalPalette.current

/** Of a row that stops or deletes. */
@Composable
internal fun dangerButtonColors(): ButtonColors =
    ButtonDefaults.filledTonalButtonColors(contentColor = palette.danger, iconColor = palette.danger)
