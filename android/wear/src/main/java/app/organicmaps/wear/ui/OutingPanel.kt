package app.organicmaps.wear.ui

import androidx.compose.foundation.layout.BoxScope
import androidx.compose.runtime.Composable
import app.organicmaps.wear.route.Navigator

/**
 * The panel over the map in the form of the settings: [minimal], or without it [usual], which tells the notices. The
 * mark is raised beside the clock out of the way of a card, not of the planning in the middle, which is beside it.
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
    val minimal = if (settings.panelForm == PanelForm.MINIMAL) MinimalPanel.of(input, isRerouting) else null
    val areNumbersCovered = show == PanelShow.NUMBERS_COVERED
    val isMarkRaised = areNumbersCovered && navigator.phase != Navigator.Phase.BUILDING
    return OutingPanel(SidePanel.of(input), minimal, areNumbersCovered, isMarkRaised)
}

@Composable
internal fun BoxScope.OutingPanelView(state: AppState, panel: OutingPanel, links: MapLinks) {
    if (panel.minimal == null) {
        SidePanelView(state, panel.usual, panel.areNumbersCovered, links)
    } else {
        MinimalPanelView(state, panel.minimal, panel.isMarkRaised, links)
    }
}
