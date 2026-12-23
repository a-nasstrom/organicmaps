package app.organicmaps.wear.core

import app.organicmaps.wear.route.Metric
import app.organicmaps.wear.route.WorkoutKind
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
                    metersToTurn = known(12),
                    isTurnFinish = flag(22),
                    isTurnDue = flag(13),
                    isOffRoute = flag(14),
                    isWrongWay = flag(15),
                    isOnApproach = flag(16),
                    metersLeft = known(17),
                    ascentLeft = known(18),
                    arrivalSeconds = known(19),
                    completion = known(20),
                )
            val input =
                SidePanelInput(
                    kind = WorkoutKind.entries.first { it.code == v[0].toInt() },
                    width = v[1],
                    height = v[2],
                    isRound = flag(3),
                    heartRate = known(4),
                    metersDone = known(5),
                    ascent = known(6),
                    averageSpeed = known(7),
                    isPositionLost = flag(8),
                    isPausedByUser = flag(9),
                    isAutoPaused = flag(10),
                    isRecording = flag(21),
                    route = route.takeIf { flag(11) },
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
            val hasRoute = input[11] != 0.0
            // One for a walk and a ride, but along the phone's route not measured here.
            val isRecording = input[21] != 0.0
            val main = if (hasRoute && !isRecording) Metric.REMAINING_DISTANCE else Metric.AVERAGE_SPEED
            assertEquals(main, panel.main.metric)
            val isCurrent = panel.state == SidePanel.State.CURRENT
            assertEquals(input[4].takeIf { !it.isNaN() && isCurrent }, panel.heartRate)
            assertEquals(input[9] != 0.0 || input[10] != 0.0, panel.isMainDimmed)
            assertEquals(input[16] != 0.0 && hasRoute, panel.isToStart)
        }
        // The first line: a walk without a route on the Apple Watch of 40 mm, every value known.
        assertEquals(
            SidePanel(
                state = SidePanel.State.CURRENT,
                heartRate = 131.0,
                turn = null,
                main = SidePanel.Field(Metric.AVERAGE_SPEED, 5.5),
                isMainDimmed = false,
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
            val isHere = input[12] < 10
            assertEquals(!isHere && (input[22] == 0.0 || !isTold), panel.turn!!.isDistanceShown)
        }
        assertEquals(0.35, withTurn.progress!!, 0.0)
        assertTrue(panels.any { SidePanel.Field(Metric.ARRIVAL, 9000.0) in it.lines })
        assertEquals(SidePanel.State.entries.toSet(), panels.map { it.state }.toSet())
    }
}
