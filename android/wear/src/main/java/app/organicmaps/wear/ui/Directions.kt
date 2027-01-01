package app.organicmaps.wear.ui

import android.text.TextDirectionHeuristics
import android.view.View
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalLayoutDirection
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextDirection
import androidx.compose.ui.unit.LayoutDirection
import androidx.wear.compose.material3.LocalTextConfiguration

/** The map with what lies over it by its place: the same in every language, as on watchOS. */
@Composable
internal fun MapDirection(content: @Composable () -> Unit) =
    CompositionLocalProvider(LocalLayoutDirection provides LayoutDirection.Ltr, content = content)

/** Words over the map, a notice or a card of them, and the questions asked there. */
@Composable
internal fun LanguageDirection(content: @Composable () -> Unit) {
    val isRtl = LocalConfiguration.current.layoutDirection == View.LAYOUT_DIRECTION_RTL
    val direction = if (isRtl) LayoutDirection.Rtl else LayoutDirection.Ltr
    CompositionLocalProvider(LocalLayoutDirection provides direction, content = content)
}

/** By its first letter; numbers alone, as coordinates, are read from the left. */
internal fun isRtl(text: String): Boolean = TextDirectionHeuristics.FIRSTSTRONG_LTR.isRtl(text, 0, text.length)

/** In the direction of its own words ([isRtl]): a Latin name in an Arabic list begins with its first letter. */
internal fun TextStyle.ofItsWords(): TextStyle = copy(textDirection = TextDirection.ContentOrLtr)

/** At the side of the other lines of a list, whichever way the line itself is read; centered where they are. */
@Composable
internal fun lineAlign(style: TextStyle): TextAlign {
    val align = LocalTextConfiguration.current.textAlign ?: style.textAlign
    return when {
        align != TextAlign.Start && align != TextAlign.Unspecified -> align
        LocalLayoutDirection.current == LayoutDirection.Rtl -> TextAlign.Right
        else -> TextAlign.Left
    }
}
