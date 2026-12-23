package app.organicmaps.wear.ui

import app.organicmaps.wear.route.Navigator.Phase
import org.junit.Assert.assertEquals
import org.junit.Test

class OnOutingTest {
    @Test
    fun aRouteFollowedOrARecordingWithoutOneBeingPlanned() {
        assertEquals(listOf(Phase.NAVIGATING), Phase.entries.filter { isOnOuting(it, isRecording = false) })
        assertEquals(
            setOf(Phase.NAVIGATING, Phase.IDLE),
            Phase.entries.filter { isOnOuting(it, isRecording = true) }.toSet(),
        )
    }
}
