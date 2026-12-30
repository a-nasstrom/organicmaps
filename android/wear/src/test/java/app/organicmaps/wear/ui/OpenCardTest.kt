package app.organicmaps.wear.ui

import app.organicmaps.wear.map.MissingMap
import app.organicmaps.wear.route.Navigator.Phase
import app.organicmaps.wear.route.Navigator.PointKind
import app.organicmaps.wear.route.RouteType
import app.organicmaps.wear.route.Trail
import app.organicmaps.wear.route.TrailKind
import app.organicmaps.wear.route.WorkoutSensors
import app.organicmaps.wear.route.WorkoutSummary
import java.util.UUID
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class OpenCardTest {
    private val trail = Trail("Andorra", 42, "GR 7", TrailKind.HIKING, 0, 320.0)
    private val map = MissingMap("Andorra", "Andorra", 1)
    private val way =
        WorkoutSummary(
            isReached = false,
            isFree = true,
            name = "",
            type = RouteType.PEDESTRIAN,
            startMillis = 1_000,
            endMillis = 61_000,
            seconds = 60.0,
            meters = 100.0,
            ascent = null,
            descent = null,
            readings = WorkoutSensors.Readings(),
            samples = emptyList(),
            track = WorkoutSummary.Track(FloatArray(0)),
            laps = emptyList(),
        )

    @Test
    fun nothingOpenHasNoCard() = assertNull(Openable().card)

    @Test
    fun theLastOpenedIsOverTheRest() {
        val all =
            Openable(isPicking = true, trail = trail, hasPhoneRoute = true, missingMap = map, hasMaps = false)
        assertEquals(OpenCard.Point, all.card)
        assertEquals(OpenCard.OfTrail(trail), all.copy(isPicking = false).card)
        assertEquals(OpenCard.PhoneRoute, all.copy(isPicking = false, trail = null).card)
        val offered = all.copy(isPicking = false, trail = null, hasPhoneRoute = false)
        assertEquals(OpenCard.MapToGet(map), offered.card)
        assertEquals(OpenCard.NoMaps, offered.copy(missingMap = null).card)
        assertEquals(OpenCard.Way(way), offered.copy(way = way).card)
    }

    @Test
    fun aPlaceHasItsOwn() {
        assertNull(Openable(hasPlace = true, trail = trail, hasPhoneRoute = true, hasMaps = false).card)
        assertEquals(OpenCard.Point, Openable(hasPlace = true, isPicking = true).card)
    }

    @Test
    fun theMarkIsOverARouteByPoints() {
        val open = Openable(isDraftOpen = true, hasPlace = true, trail = trail, missingMap = map, hasMaps = false)
        assertEquals(OpenCard.Draft, open.card)
        assertTrue(OpenCard.Draft.isClosed)
        assertEquals(OpenCard.Point, open.copy(isPicking = true).card)
    }

    @Test
    fun aRoutePlannedIsOverWhatWasShown() {
        val building = Openable(trail = trail, way = way, step = RouteStep.Building, phase = Phase.BUILDING)
        assertEquals(OpenCard.Step(RouteStep.Building), building.card)
        val asked = RouteStep.Ask(PointKind.FINISH)
        assertEquals(OpenCard.Step(asked), Openable(step = asked, hasPhoneRoute = true).card)
    }

    // As a place: for its "To here" to move the finish, or to be looked at on the way.
    @Test
    fun aTrailOpenedIsOverTheRoute() {
        val planned = Openable(trail = trail, step = RouteStep.Ready, phase = Phase.PREVIEW)
        assertEquals(OpenCard.OfTrail(trail), planned.card)
        assertEquals(OpenCard.Step(RouteStep.Ready), planned.copy(trail = null).card)
        val onWay = Openable(trail = trail, askedStop = UUID.randomUUID(), phase = Phase.NAVIGATING, isRecording = true)
        assertEquals(OpenCard.OfTrail(trail), onWay.card)
    }

    @Test
    fun anOutingHasNoneByItself() {
        assertNull(Openable(way = way, missingMap = map, phase = Phase.NAVIGATING, isRecording = true).card)
        assertNull(Openable(way = way, hasPhoneRoute = true, missingMap = map, isRecording = true).card)
        // A trail tapped while a workout is recorded.
        assertEquals(OpenCard.OfTrail(trail), Openable(trail = trail, isRecording = true).card)
    }

    @Test
    fun aStopPassedByWaitsUnderWhatTheUserOpened() {
        val id = UUID.randomUUID()
        val asked = Openable(askedStop = id, phase = Phase.NAVIGATING, isRecording = true, hasMaps = false)
        assertEquals(OpenCard.MissedStop(id), asked.card)
        assertTrue(OpenCard.MissedStop(id).isClosed)
        assertEquals(OpenCard.Point, asked.copy(isPicking = true).card)
        assertNull(asked.copy(hasPlace = true).card)
    }

    @Test
    fun thePhoneGuidingLeavesTheMapFree() {
        val guiding = Openable(hasPhoneRoute = true, isPhoneGuiding = true, missingMap = map)
        assertNull(guiding.card)
        assertEquals(OpenCard.Point, guiding.copy(isPicking = true).card)
        assertEquals(OpenCard.NoMaps, guiding.copy(hasMaps = false).card)
    }

    @Test
    fun onlyTheOneWithoutMapsHasNoCross() {
        assertFalse(OpenCard.NoMaps.isClosed)
        assertTrue(OpenCard.PhoneRoute.isClosed)
    }
}
