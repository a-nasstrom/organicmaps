package app.organicmaps.wear.ui

import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.snap
import androidx.compose.animation.core.tween
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.getValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawWithContent
import androidx.compose.ui.graphics.drawscope.translate
import app.organicmaps.wear.map.Returning
import app.organicmaps.wear.route.Navigator

/**
 * The panel over the map in the form of the settings, or under a card and while a route is planned always the small
 * one: [minimal], or without it [usual], which tells the notices. The mark is raised beside the clock out of the way of
 * a card.
 */
internal class OutingPanel(
    val usual: SidePanel,
    val minimal: MinimalPanel?,
    val areNumbersCovered: Boolean,
    val isMarkRaised: Boolean,
) {
    /** Of the map's width, taken by it. */
    val share: Double get() = minimal?.share ?: usual.share

    /** What the notices are told by and stay beside: the mark too, though it takes nothing of the map. */
    val beside: SidePanel
        get() = if (minimal == null) usual else usual.copy(share = (markLeft(isMarkRaised) + MARK_SIZE).toDouble())
}

/** The panel now, null when there is none. */
internal fun AppState.outingPanel(isRound: Boolean): OutingPanel? {
    val show = panelShow
    if (show == PanelShow.HIDDEN) return null
    val input = sidePanelInput(isRound)
    val isRerouting = navigator.phase == Navigator.Phase.NAVIGATING && navigator.guide.isRerouting
    val isMark = settings.panelForm == PanelForm.MINIMAL || show == PanelShow.MARK
    return OutingPanel(
        SidePanel.of(input),
        minimal = if (isMark) MinimalPanel.of(input, isRerouting) else null,
        areNumbersCovered = show == PanelShow.NUMBERS_COVERED,
        isMarkRaised = show != PanelShow.WHOLE,
    )
}

/**
 * Where the mark is only for a while, the usual panel slides out of the screen and back as the map's followed position
 * goes to its new place, the mark coming in meanwhile.
 */
@Composable
internal fun BoxScope.OutingPanelView(state: AppState, panel: OutingPanel, links: MapLinks) {
    val minimal = panel.minimal
    if (state.settings.panelForm == PanelForm.MINIMAL) {
        if (minimal != null) MinimalPanelView(state, minimal, panel.isMarkRaised, links)
        return
    }
    val slide = if (LocalMovesOn.current) tween<Float>(Returning.MIN_MS) else snap()
    val shown by animateFloatAsState(if (minimal == null) 1f else 0f, slide, label = "panel")
    if (shown > 0) {
        // Only drawn aside: what lies over the map is told once, not at each step.
        val controls = LocalMapControls.current.takeIf { minimal == null }
        val aside =
            Modifier.fillMaxSize().drawWithContent {
                translate(left = (shown - 1) * size.width * panel.usual.share.toFloat()) {
                    this@drawWithContent.drawContent()
                }
            }
        CompositionLocalProvider(LocalMapControls provides controls) {
            Box(aside) { SidePanelView(state, panel.usual, panel.areNumbersCovered, links) }
        }
    }
    if (minimal != null) MinimalPanelView(state, minimal, panel.isMarkRaised, links, alpha = { 1 - shown })
}
