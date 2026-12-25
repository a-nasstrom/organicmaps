package app.organicmaps.wear.ui

import androidx.compose.runtime.Composable
import androidx.compose.runtime.ReadOnlyComposable
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.graphics.Color
import androidx.wear.compose.material3.ButtonColors
import androidx.wear.compose.material3.ButtonDefaults
import app.organicmaps.wear.map.Palette

/** The colors of the view shown, given by [WearApp]. */
internal val LocalPalette = staticCompositionLocalOf<Palette> { error("No palette is given") }

internal val palette: Palette
    @Composable
    @ReadOnlyComposable
    get() = LocalPalette.current

// The flag, the bin and the heart: each has one color by what it tells on every screen, as on watchOS.

/** The flag of an action: it leads to the place. */
internal val Palette.flagTo: Color
    get() = action

/** The flag as a mark: the route's finish. */
internal val Palette.flagOfFinish: Color
    get() = primaryText

/** The bin, and the words of a removal. */
internal val Palette.bin: Color
    get() = danger

/** The filled heart: a saved place, the heart rate. */
internal val Palette.heartFilled: Color
    get() = heart

/** The heart's outline: a place not saved yet. */
internal val Palette.heartOutline: Color
    get() = primaryText

/** Of a button that removes. */
@Composable
internal fun removalButtonColors(): ButtonColors =
    ButtonDefaults.filledTonalButtonColors(contentColor = palette.bin, iconColor = palette.bin)

/** Of a row that stops. */
@Composable
internal fun dangerButtonColors(): ButtonColors =
    ButtonDefaults.filledTonalButtonColors(contentColor = palette.danger, iconColor = palette.danger)
