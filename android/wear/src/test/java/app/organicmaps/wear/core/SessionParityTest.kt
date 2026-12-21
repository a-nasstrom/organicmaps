package app.organicmaps.wear.core

import java.io.File
import kotlin.math.abs
import kotlin.math.max
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Assert.fail
import org.junit.Test

/**
 * The parity harness on the Kotlin side (libs/wearable/wearable_tests/README.md): what the bridge's JNI functions
 * return for each recorded outing (<name>.wear, checked against the bridge built for the host by wear_bridge_tests.cpp)
 * read with the app's own layout constants gives what the core replays the same journal to (<name>.expected). A JVM test
 * cannot load the JNI library; the constants are compile-time ones, so SessionNative itself is never loaded.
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

    private fun List<Line>.all(key: String): List<List<Double?>> = filter { it.key == key }.map { it.values }

    private fun same(what: String, expected: Double?, actual: Double?) {
        if (expected == null || actual == null) {
            assertEquals(what, expected, actual)
            return
        }
        val tolerance = if (abs(expected) > 1e9) 0.5 else 1e-6 * max(1.0, abs(expected))
        assertTrue("$what: $expected expected, $actual given", abs(expected - actual) <= tolerance)
    }

    @Test
    fun theBridgeTellsWhatTheCoreReplays() {
        for (name in NAMES) {
            val expected = read(name, ".expected")
            val wear = read(name, ".wear")

            // wearable::WorkoutSession::Snapshot in the core's order, SessionNative.Snapshot in the bridge's.
            val snapshot = expected.one("snapshot")
            val native = wear.one("snapshot")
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
            assertEquals(name, snapshot.size, layout.size)
            layout.forEachIndexed { i, index -> same("$name snapshot $i", snapshot[i], native[index]) }
            // Every fixture ends with its summary saved.
            assertEquals(name, SessionNative.ENDED.toDouble(), native[SessionNative.Snapshot.STATE])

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
            // The pauses' wall times, then the laps by hand.
            val pauses = expected.all("pause")
            var at = SessionNative.Summary.PAUSE_COUNT
            assertEquals(name, pauses.size, values[at++]!!.toInt())
            for (pause in pauses) {
                same("$name pause from", pause[2], values[at++])
                same("$name pause to", pause[3], values[at++])
            }
            val laps = expected.all("hand_lap")
            assertEquals(name, laps.size, values[at++]!!.toInt())
            for (lap in laps) {
                same("$name lap meters", lap[0], values[at++])
                same("$name lap seconds", lap[1], values[at++])
            }

            // The events: their types are SessionNative's EVENT_ constants.
            val events = expected.all("event")
            val raw = wear.one("events")
            assertEquals(name, events.size * SessionNative.EVENT_SIZE, raw.size)
            events.forEachIndexed { i, event ->
                event.forEachIndexed { j, value ->
                    same("$name event $i.$j", value, raw[i * SessionNative.EVENT_SIZE + j])
                }
            }
            val types = setOf(
                SessionNative.EVENT_PAUSED,
                SessionNative.EVENT_RESUMED,
                SessionNative.EVENT_LAP,
                SessionNative.EVENT_BACK_AT_START,
            )
            assertTrue(name, events.all { it[0]!!.toInt() in types })

            // The last sample and the last position of the way, by SAMPLE_SIZE and TRACK_SIZE.
            val samples = expected.one("samples")
            val nativeSamples = wear.one("samples")
            assertEquals(name, samples[0], nativeSamples[0])
            if (samples[0]!! > 0) {
                assertEquals(name, SessionNative.SAMPLE_SIZE, nativeSamples.size - 1)
                for (i in 1..SessionNative.SAMPLE_SIZE) same("$name sample $i", samples[i], nativeSamples[i])
            }
            val track = expected.one("track")
            val nativeTrack = wear.one("track")
            assertEquals(name, track[0], nativeTrack[0])
            if (track[0]!! > 0) {
                assertEquals(name, SessionNative.TRACK_SIZE, nativeTrack.size - 1)
                for (i in 1..SessionNative.TRACK_SIZE) same("$name track $i", track[i], nativeTrack[i])
            }
            same("$name passed", expected.one("passed")[0], wear.one("passed")[0])
            assertEquals(name, expected.first { it.key == "route_id" }.text, wear.first { it.key == "route_id" }.text)
        }
    }

    private companion object {
        val NAMES = listOf("walk_stops", "ride", "route_walk", "kill_recover", "saving_stand", "gps_lost")
    }
}
