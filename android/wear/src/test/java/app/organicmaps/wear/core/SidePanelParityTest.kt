package app.organicmaps.wear.core

import app.organicmaps.wear.route.Metric
import app.organicmaps.wear.ui.MinimalPanel
import app.organicmaps.wear.ui.SidePanel
import app.organicmaps.wear.ui.SidePanelInput
import java.io.File
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * The Kotlin side of the side panel's parity (libs/wearable/wearable_tests/side_panel_cases.hpp): the values of the
 * committed lines are the arrays of the bridge, asked with them by wear_bridge_tests.cpp. Here the app writes the same
 * arrays and reads them as the core meant them. A JVM test cannot load the JNI library: SidePanelNative, whose
 * constants are compile-time ones, is never loaded.
 */
class SidePanelParityTest {
    // The lines with this key, NaN for a value not known.
    private fun lines(key: String): List<DoubleArray> {
        val name = "data/test_data/wearable/parity/side_panel.expected"
        val root = generateSequence(File("").absoluteFile) { it.parentFile }.first { File(it, name).isFile }
        return File(root, name).readLines().map { it.trim().split(' ') }.filter { it[0] == key }.map { words ->
            words.drop(1).map { if (it == "none") Double.NaN else it.toDouble() }.toDoubleArray()
        }
    }

    @Test
    fun theInputIsWrittenAsTheBridgeReadsIt() {
        val inputs = lines("panel_in")
        assertTrue(inputs.isNotEmpty())
        inputs.forEach { v ->
            fun known(index: Int) = v[index].takeIf { !it.isNaN() }

            fun flag(index: Int) = v[index] != 0.0
            val route =
                SidePanelInput.Route(
                    metersToTurn = known(13),
                    isTurnFinish = flag(14),
                    isTurnDue = flag(15),
                    isOffRoute = flag(16),
                    metersToRoute = known(23),
                    isWrongWay = flag(17),
                    isOnApproach = flag(18),
                    metersLeft = known(19),
                    ascentLeft = known(20),
                    arrivalSeconds = known(21),
                    completion = known(22),
                )
            val input =
                SidePanelInput(
                    isRound = flag(0),
                    heartRate = known(1),
                    maxHeartRate = known(2),
                    metersDone = known(3),
                    ascent = known(4),
                    averageSpeed = known(5),
                    isPositionLost = flag(6),
                    isPauseProvisional = flag(7),
                    isWaitingToResume = flag(8),
                    isPausedByUser = flag(9),
                    isAutoPaused = flag(10),
                    isRecording = flag(11),
                    route = route.takeIf { flag(12) },
                )
            assertArrayEquals(v, input.write(), 0.0)
        }
    }

    @Test
    fun theAnswerIsReadAsTheCoreMeantIt() {
        val panels = lines("panel").map(SidePanel::read)
        val inputs = lines("panel_in")
        assertEquals(inputs.size, panels.size)
        inputs.zip(panels).forEach { (input, panel) ->
            val hasRoute = input[12] != 0.0
            // But along the phone's route not measured here.
            val isRecording = input[11] != 0.0
            val main = if (hasRoute && !isRecording) Metric.REMAINING_DISTANCE else Metric.AVERAGE_SPEED
            assertEquals(main, panel.main.metric)
            val isCurrent = panel.state == SidePanel.State.CURRENT
            assertEquals(input[1].takeIf { !it.isNaN() && isCurrent }, panel.heartRate)
            assertEquals(input[6] != 0.0 || input[8] != 0.0, panel.isPositionLostTold)
            assertEquals(input[18] != 0.0 && hasRoute, panel.isToStart)
            // But for the wrong way, told by its notice.
            assertEquals(input[23].takeIf { !it.isNaN() && input[17] == 0.0 }, panel.metersToRoute)
        }
        // The first line: without a route on a rectangular screen, every value known.
        assertEquals(
            SidePanel(
                state = SidePanel.State.CURRENT,
                heartRate = 131.0,
                heartZone = 3,
                isPositionLostTold = false,
                turn = null,
                metersToRoute = null,
                main = SidePanel.Field(Metric.AVERAGE_SPEED, 5.5),
                lines = listOf(SidePanel.Field(Metric.ASCENT, 310.0), SidePanel.Field(Metric.DISTANCE, 4200.0)),
                isToStart = false,
                progress = null,
                share = 0.38,
            ),
            panels.first(),
        )
        val withTurn = panels.first { it.turn?.isEmphasised == true }
        assertEquals(SidePanel.Turn(120.0, true), withTurn.turn)
        assertEquals(
            listOf(SidePanel.Field(Metric.REMAINING_ASCENT, 540.0), SidePanel.Field(Metric.REMAINING_DISTANCE, 7800.0)),
            withTurn.lines,
        )
        // The finish's distance once: alone in the large number without a workout. None at the turn.
        inputs.zip(panels).filter { (_, panel) -> panel.turn != null }.forEach { (input, panel) ->
            val isTold = panel.main.metric == Metric.REMAINING_DISTANCE && panel.main.value != null
            val isHere = input[13] < 10
            assertEquals(!isHere && (input[14] == 0.0 || !isTold), panel.turn!!.isDistanceShown)
        }
        val offRoute = panels.filter { it.metersToRoute != null }
        assertTrue(offRoute.isNotEmpty() && offRoute.all { it.turn == null })
        assertEquals(0.35, withTurn.progress!!, 0.0)
        assertTrue(panels.any { SidePanel.Field(Metric.ARRIVAL, 9000.0) in it.lines })
        assertEquals(SidePanel.State.entries.toSet(), panels.map { it.state }.toSet())
        assertEquals((0..5).toSet(), panels.mapNotNull { it.heartZone }.toSet())
    }

    @Test
    fun theMinimalAnswerIsReadAsTheCoreMeantIt() {
        val inputs = lines("minimal_in")
        val panels = lines("minimal").map(MinimalPanel::read)
        assertEquals(inputs.size, panels.size)
        inputs.zip(panels).forEach { (input, panel) ->
            assertEquals(input.last() != 0.0, panel.state == MinimalPanel.State.REROUTING)
            val isMeasured = input[12] == 0.0 || input[11] != 0.0
            assertEquals(if (isMeasured) Metric.AVERAGE_SPEED else Metric.REMAINING_DISTANCE, panel.main.metric)
            assertEquals(input[if (isMeasured) 5 else 19].takeIf { !it.isNaN() }, panel.main.value)
            panel.turn?.let { assertEquals(SidePanel.Turn(input[13], true, input[13] >= 10), it) }
            assertEquals(0.0, panel.share, 0.0)
            val isOff = panel.state == MinimalPanel.State.OFF_ROUTE
            val metersToRoute = input[SidePanelNative.Input.METERS_TO_ROUTE]
            assertEquals(metersToRoute.takeIf { isOff && !it.isNaN() }, panel.metersToRoute)
            assertTrue(!panel.isSignAlone || (panel.turn == null && panel.metersToRoute == null))
        }
        assertTrue(panels.filter { it.state == MinimalPanel.State.WRONG_WAY }.all { it.isSignAlone })
        assertTrue(panels.any { it.turn != null } && panels.any { it.progress == 0.35 })
        assertTrue(panels.any { it.metersToRoute == 35.0 })
        assertTrue(inputs.zip(panels).all { (input, panel) -> input[12] != 0.0 || panel.progress == null })
        assertEquals(MinimalPanel.State.entries.toSet(), panels.map { it.state }.toSet())
    }
}
