package app.organicmaps.wear.map

import androidx.compose.ui.graphics.Color
import app.organicmaps.wear.core.WearMapNative

/** How the app looks (wearable::View), by the core's numbers: the map, the route, the position and the interface. */
internal enum class View {
    LIGHT,
    DARK,
    NEON_BLUE,
    ROADSTER,
}

/**
 * The colors of a [View] by what they tell, not by the widget they are in (wearable/look.hpp tells more of each), in
 * the core's order. A widget may lay a surface over the map with its own opacity.
 */
internal data class Palette(
    val panel: Color,
    val panelEdge: Color,
    val cardSurface: Color,
    val primaryText: Color,
    val secondaryText: Color,
    val accent: Color,
    val action: Color,
    val good: Color,
    val danger: Color,
    val pause: Color,
    val heart: Color,
    val fillText: Color,
    val turnArrow: Color,
    val turnSurface: Color,
    val noticeText: Color,
    val noticeSurface: Color,
    val goodSurface: Color,
    val warningSurface: Color,
    val dangerSurface: Color,
    val waterSurface: Color,
    val capsule: Color,
    val capsuleText: Color,
    val badge: Color,
    val badgeSymbol: Color,
    val route: Color,
    val routeOutline: Color,
    val approach: Color,
    val chevron: Color,
    val stop: Color,
    val start: Color,
    val stopLetter: Color,
    val position: Color,
    val positionRim: Color,
    val progressDone: Color,
    val otherWay: Color,
    val otherWayOutline: Color,
) {
    companion object {
        private val palettes: List<Palette> = read(WearMapNative.nativeLooks())

        fun of(view: View): Palette = palettes[view.ordinal]

        // A view or a color added on one side only fails here, at once, as the lists' enums (ScreenLists).
        private fun read(colors: IntArray): List<Palette> {
            check(colors.size == View.entries.size * COLORS) {
                "The looks differ from the core's: ${View.entries.size} of $COLORS colors, not ${colors.size} in all"
            }
            return colors.toList().chunked(COLORS) { look -> of(look.map(::Color).iterator()) }
        }

        // The arguments are read in their order.
        private fun of(colors: Iterator<Color>) = Palette(
            panel = colors.next(),
            panelEdge = colors.next(),
            cardSurface = colors.next(),
            primaryText = colors.next(),
            secondaryText = colors.next(),
            accent = colors.next(),
            action = colors.next(),
            good = colors.next(),
            danger = colors.next(),
            pause = colors.next(),
            heart = colors.next(),
            fillText = colors.next(),
            turnArrow = colors.next(),
            turnSurface = colors.next(),
            noticeText = colors.next(),
            noticeSurface = colors.next(),
            goodSurface = colors.next(),
            warningSurface = colors.next(),
            dangerSurface = colors.next(),
            waterSurface = colors.next(),
            capsule = colors.next(),
            capsuleText = colors.next(),
            badge = colors.next(),
            badgeSymbol = colors.next(),
            route = colors.next(),
            routeOutline = colors.next(),
            approach = colors.next(),
            chevron = colors.next(),
            stop = colors.next(),
            start = colors.next(),
            stopLetter = colors.next(),
            position = colors.next(),
            positionRim = colors.next(),
            progressDone = colors.next(),
            otherWay = colors.next(),
            otherWayOutline = colors.next(),
        )

        private const val COLORS = 36
    }
}
