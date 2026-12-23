package app.organicmaps.wear.core

import app.organicmaps.wear.route.NavigationState
import java.io.File
import kotlin.math.abs
import kotlin.math.max
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Assert.fail
import org.junit.Test

/**
 * The parity harness on the Kotlin side (libs/wearable/wearable_tests/README.md): what the bridge's JNI functions
 * returned for each recorded outing, driven call by call as the app calls them (<name>.wear, checked against the bridge
 * built for the host by wear_bridge_tests.cpp), read with the app's own layout constants and NavigationState.read, is
 * what the outing showed live in the core (<name>.expected). A JVM test cannot load the JNI library; the constants are
 * compile-time ones, so SessionNative itself is never loaded.
 */
class SessionParityTest {
    private class Line(val key: String, val text: String, val values: List<Double?>)

    private fun read(name: String, extension: String): List<Line> {
        val file = File(folder(), name + extension)
        assertTrue("$file", file.exists())
        return file.readLines().filter { it.isNotBlank() && !it.startsWith("#") }.map { row ->
            val words = row.split(' ')
            var text = ""
            val values = mutableListOf<Double?>()
            for (word in words.drop(1)) {
                if (word == "none") {
                    values.add(null)
                } else {
                    val number = word.toDoubleOrNull()
                    if (number == null) text = word else values.add(number)
                }
            }
            assertTrue("Not a number in $file: $row", values.all { it == null || it.isFinite() })
            Line(words[0], text, values)
        }
    }

    // The repository's data folder, from the module's directory the unit tests run in.
    private fun folder(): File {
        var dir: File? = File("").absoluteFile
        while (dir != null) {
            val candidate = File(dir, "data/test_data/wearable/parity")
            if (candidate.isDirectory) return candidate
            dir = dir.parentFile
        }
        fail("No data/test_data/wearable/parity above ${File("").absolutePath}")
        error("unreachable")
    }

    private fun List<Line>.one(key: String): List<Double?> = first { it.key == key }.values

    private fun List<Line>.all(key: String): List<Line> = filter { it.key == key }

    private fun same(what: String, expected: Double?, actual: Double?) {
        if (expected == null || actual == null) {
            assertEquals(what, expected, actual)
            return
        }
        val tolerance = if (abs(expected) > WALL_TIMES) 0.5 else 1e-6 * max(1.0, abs(expected))
        assertTrue("$what: $expected expected, $actual given", abs(expected - actual) <= tolerance)
    }

    private fun flag(value: Boolean): Double = if (value) 1.0 else 0.0

    @Test
    fun theBridgeTellsWhatTheCoreShowed() {
        for (name in NAMES) {
            val expected = read(name, ".expected")
            val wear = read(name, ".wear")

            checkSnapshots(name, expected, wear)
            checkEvents(name, expected, wear)
            checkSummary(name, expected, wear)
            checkSamplesAndWay(name, expected, wear)
            checkPassedAndHeader(name, expected, wear)
            checkOutings(name, expected, wear)
            checkMarksAndWaysBack(name, expected, wear)
            checkGuidance(name, expected.all("nav"), expected.all("arrival"), wear.all("nav"))
        }
    }

    // The outing for the arrival's rests (wearable::RestRatio::Outing) each 10 s, read by SessionNative.Outing.
    private fun checkOutings(name: String, expected: List<Line>, wear: List<Line>) {
        val outings = expected.all("outing")
        val native = wear.all("outing")
        assertEquals(name, outings.size, native.size)
        val start = expected.one("summary")[0]
        outings.zip(native).forEach { (core, n) ->
            val at = core.values[0]
            same("$name outing $at start", start, n.values[SessionNative.Outing.ID])
            same("$name outing $at moving", core.values[1], n.values[SessionNative.Outing.MOVING_SECONDS])
            same("$name outing $at rests", core.values[2], n.values[SessionNative.Outing.REST_SECONDS])
        }
    }

    // wearable::WorkoutSession::Snapshot in the core's order (after its second), SessionNative.Snapshot in the
    // bridge's, each 10 s of the outing.
    private fun checkSnapshots(name: String, expected: List<Line>, wear: List<Line>) {
        val layout =
            listOf(
                SessionNative.Snapshot.STATE,
                SessionNative.Snapshot.MOVING_SECONDS,
                SessionNative.Snapshot.SHOWN_MOVING_SECONDS,
                SessionNative.Snapshot.TOTAL_SECONDS,
                SessionNative.Snapshot.METERS,
                SessionNative.Snapshot.CURRENT_SPEED,
                SessionNative.Snapshot.AVERAGE_SPEED,
                SessionNative.Snapshot.ALTITUDE,
                SessionNative.Snapshot.ASCENT,
                SessionNative.Snapshot.DESCENT,
                SessionNative.Snapshot.HEART_RATE,
                SessionNative.Snapshot.LAP_COUNT,
                SessionNative.Snapshot.POSITION_LOST,
                SessionNative.Snapshot.IS_MOVING,
            )
        val snapshots = expected.all("snapshot")
        val nativeSnapshots = wear.all("snapshot")
        assertEquals(name, snapshots.size, nativeSnapshots.size)
        snapshots.zip(nativeSnapshots).forEach { (core, native) ->
            val at = core.values[0]
            same("$name snapshot time", at, native.values[0])
            layout.forEachIndexed { i, index ->
                same(
                    "$name snapshot $at value $i",
                    core.values[i + 1],
                    native.values[
                        index +
                            1,
                    ],
                )
            }
        }
    }

    // The events, as the app reads them: SessionNative.EVENT_SIZE values, the types its EVENT_ constants.
    private fun checkEvents(name: String, expected: List<Line>, wear: List<Line>) {
        val events = expected.all("event")
        val nativeEvents = wear.all("event")
        assertEquals(name, events.size, nativeEvents.size)
        val types =
            setOf(
                SessionNative.EVENT_PAUSED,
                SessionNative.EVENT_RESUMED,
                SessionNative.EVENT_LAP,
                SessionNative.EVENT_BACK_AT_START,
                SessionNative.EVENT_WITHDRAWN,
            )
        events.zip(nativeEvents).forEachIndexed { i, (core, native) ->
            assertEquals(name, SessionNative.EVENT_SIZE, native.values.size)
            assertTrue(name, native.values[0]!!.toInt() in types)
            core.values.forEachIndexed { j, value -> same("$name event $i.$j", value, native.values[j]) }
        }
    }

    // The summary, its pauses' wall times and its laps by hand.
    private fun checkSummary(name: String, expected: List<Line>, wear: List<Line>) {
        val summary = expected.one("summary")
        val values = wear.one("summary")
        listOf(
            SessionNative.Summary.WALL_START,
            SessionNative.Summary.WALL_END,
            SessionNative.Summary.MOVING_SECONDS,
            SessionNative.Summary.TOTAL_SECONDS,
            SessionNative.Summary.METERS,
            SessionNative.Summary.ASCENT,
            SessionNative.Summary.DESCENT,
            SessionNative.Summary.AVERAGE_HEART_RATE,
            SessionNative.Summary.MAX_HEART_RATE,
        ).forEachIndexed { i, index -> same("$name summary $i", summary[i], values[index]) }
        val pauses = expected.all("pause")
        var at = SessionNative.Summary.PAUSE_COUNT
        assertEquals(name, pauses.size, values[at++]!!.toInt())
        for (pause in pauses) {
            same("$name pause from", pause.values[2], values[at++])
            same("$name pause to", pause.values[3], values[at++])
        }
        val laps = expected.all("hand_lap")
        assertEquals(name, laps.size, values[at++]!!.toInt())
        for (lap in laps) {
            same("$name lap meters", lap.values[0], values[at++])
            same("$name lap seconds", lap.values[1], values[at++])
        }
        assertEquals(name, values.size, at)
    }

    // Every sample and every point of the way, SAMPLE_SIZE and TRACK_SIZE values each.
    private fun checkSamplesAndWay(name: String, expected: List<Line>, wear: List<Line>) {
        for ((key, size) in listOf("sample" to SessionNative.SAMPLE_SIZE, "track" to SessionNative.TRACK_SIZE)) {
            val core = expected.all(key)
            val native = wear.all(key)
            assertEquals("$name $key", core.size, native.size)
            core.zip(native).forEachIndexed { i, (c, n) ->
                assertEquals("$name $key $i", size, n.values.size)
                c.values.forEachIndexed { j, value -> same("$name $key $i.$j", value, n.values[j]) }
            }
        }
    }

    private fun checkPassedAndHeader(name: String, expected: List<Line>, wear: List<Line>) {
        same("$name passed", expected.one("passed")[0], wear.one("passed")[0])
        assertEquals(name, expected.first { it.key == "route_id" }.text, wear.first { it.key == "route_id" }.text)
        // The kind, the free recording, the approach, the laps: header values 0, 3, 4 and 5.
        val header = expected.one("header")
        val nativeHeader = wear.one("header")
        listOf(0, 3, 4, 5).forEachIndexed { i, index ->
            same("$name header $index", header[index], nativeHeader[i])
        }
    }

    // The marks, what Back offers by each setting and the ways back, read by SessionNative's MARK_SIZE,
    // BACK_CHOICE_SIZE and WayBack.
    private fun checkMarksAndWaysBack(name: String, expected: List<Line>, wear: List<Line>) {
        val marks = expected.all("mark")
        assertEquals(name, marks.size, wear.all("mark").size)
        marks.zip(wear.all("mark")).forEach { (core, native) ->
            assertEquals(name, SessionNative.MARK_SIZE, native.values.size)
            core.values.forEachIndexed { i, value -> same("$name mark value $i", value, native.values[i]) }
        }
        val choices =
            wear.all("back_choices").flatMap { line ->
                line.values.drop(1).chunked(SessionNative.BACK_CHOICE_SIZE).map { listOf(line.values[0]) + it }
            }
        assertEquals(name, expected.all("back_choice").map { it.values }, choices)

        val points = ArrayDeque(expected.all("way_back_point"))
        val ways = expected.all("way_back")
        assertEquals(name, ways.size, wear.all("way_back").size)
        ways.zip(wear.all("way_back")).forEach { (core, native) ->
            same("$name way back lat", core.values[2], native.values[SessionNative.WayBack.TARGET_LAT])
            same("$name way back lon", core.values[3], native.values[SessionNative.WayBack.TARGET_LON])
            val count = native.values[SessionNative.WayBack.BREAK_COUNT]!!.toInt()
            val rest = native.values.drop(SessionNative.WayBack.BREAKS)
            val breaks = rest.take(count).map { it!!.toInt() }
            rest.drop(count).chunked(2).forEachIndexed { i, (lat, lon) ->
                val point = points.removeFirst().values
                same("$name way back mark", core.values[0], point[0])
                same("$name way back $i lat", point[1], lat)
                same("$name way back $i lon", point[2], lon)
                same("$name way back $i break", point[3], flag(i in breaks))
            }
        }
        assertTrue(name, points.isEmpty())
    }

    // The router's buffers (WearRouter::Update), read by NavigationState.read as Guide.kt reads them, are the core's
    // guidance at each position, the arrival with the rests too.
    private fun checkGuidance(name: String, core: List<Line>, arrivals: List<Line>, native: List<Line>) {
        if (native.isEmpty()) return
        assertEquals(name, core.size, native.size)
        assertEquals(name, core.size, arrivals.size)
        core.zip(native).forEachIndexed { index, (c, n) ->
            val at = c.values[0]
            same("$name nav time", at, n.values[0])
            val bytes = n.text.removePrefix("x").chunked(2).map { it.toInt(HEX).toByte() }.toByteArray()
            val state = NavigationState.read(bytes)
            assertNotNull(name, state)
            state!!
            // wearable::RouteFollower::Notice by its name: the Kotlin enum is read by the core's number.
            assertEquals("$name nav $at notice", CORE_NOTICES[c.values[1]!!.toInt()], state.notice.name)
            val read =
                listOf(
                    c.values[1],
                    flag(state.onRoute),
                    flag(state.isFinished),
                    flag(state.isStopReached),
                    flag(state.isWrongWay),
                    flag(state.snap != null),
                    flag(state.isOffRoute),
                    flag(state.isOnApproach),
                    flag(state.isRouteStarted),
                    flag(state.rebuilds),
                    flag(state.isBrief),
                    flag(state.isTurnPanelDue),
                    state.metersToTurn,
                    state.metersLeft,
                    state.secondsLeft,
                    state.routeMetersLeft,
                    state.completion,
                    state.rejoinMeters,
                    state.rejoinCourse,
                )
            read.forEachIndexed { i, value -> same("$name nav $at value ${i + 1}", c.values[i + 1], value) }
            same("$name arrival $at", arrivals[index].values[1], state.arrivalSeconds)
        }
    }

    private companion object {
        val NAMES =
            listOf(
                "walk_stops",
                "ride",
                "route_walk",
                "road_reroute",
                "track_walk",
                "kill_recover",
                "torn_tail",
                "saving_stand",
                "gps_lost",
                "walk_rests",
                "baro_walk",
                "back_walk",
            )

        // wearable::RouteFollower::Notice, in its order.
        val CORE_NOTICES =
            listOf("NONE", "APPROACHING", "TURN", "TURN_AROUND", "OFF_ROUTE", "BACK_ON_ROUTE", "ROUTE_START")
        const val WALL_TIMES = 1e9
        const val HEX = 16
    }
}
