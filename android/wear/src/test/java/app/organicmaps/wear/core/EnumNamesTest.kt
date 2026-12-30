package app.organicmaps.wear.core

import app.organicmaps.wear.map.PickedPoint
import app.organicmaps.wear.map.View
import app.organicmaps.wear.route.DraftButton
import app.organicmaps.wear.route.DraftCross
import app.organicmaps.wear.route.DraftDetails
import app.organicmaps.wear.route.DraftOtherStart
import app.organicmaps.wear.route.DraftTitle
import app.organicmaps.wear.route.EndChoice
import app.organicmaps.wear.route.LoopClimb
import app.organicmaps.wear.route.LoopSurface
import app.organicmaps.wear.route.Metric
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.RouteEnd
import app.organicmaps.wear.ui.MinimalPanel
import app.organicmaps.wear.ui.PanelForm
import app.organicmaps.wear.ui.PanelNotice
import app.organicmaps.wear.ui.PanelShow
import app.organicmaps.wear.ui.ScreenLists
import app.organicmaps.wear.ui.SidePanel
import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Test

/**
 * The enums that follow the core's by number, entry by entry with its names (enum_names_tests.cpp): the sizes checked
 * at the start (ScreenLists, SidePanelNative) do not tell two entries swapped.
 */
class EnumNamesTest {
    @Test
    fun entriesAreInTheCoresOrder() {
        val own =
            mapOf(
                "Card" to ScreenLists.Card.entries,
                "DraftButton" to DraftButton.entries,
                "DraftCross" to DraftCross.entries,
                "DraftDetails" to DraftDetails.entries,
                "DraftOtherStart" to DraftOtherStart.entries,
                "DraftTitle" to DraftTitle.entries,
                "EndChoice" to EndChoice.entries,
                "LoopClimb" to LoopClimb.entries,
                "LoopSurface" to LoopSurface.entries,
                "MenuEntry" to ScreenLists.MenuEntry.entries,
                "Metric" to Metric.entries,
                "MinimalState" to MinimalPanel.State.entries,
                "Notice" to PanelNotice.entries,
                "OutingPhase" to Navigator.Phase.entries,
                "OutingState" to SidePanel.State.entries,
                "Page" to ScreenLists.Page.entries,
                "PanelForm" to PanelForm.entries,
                "PanelShow" to PanelShow.entries,
                "PickedKind" to PickedPoint.Kind.entries,
                "PlaceAction" to ScreenLists.PlaceAction.entries,
                "RouteEnd" to RouteEnd.entries,
                "SettingsRow" to ScreenLists.SettingsRow.entries,
                "View" to View.entries,
            ).mapValues { (_, entries) -> entries.map { it.name.replace("_", "").lowercase() } }
        assertEquals(core(), own)
    }

    private fun core(): Map<String, List<String>> {
        val name = "data/test_data/wearable/parity/enums.expected"
        val root = generateSequence(File("").absoluteFile) { it.parentFile }.first { File(it, name).isFile }
        return File(root, name).readLines().map { it.split(' ') }.associate { words ->
            words.first() to words.drop(1).map(String::lowercase)
        }
    }
}
