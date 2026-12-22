package app.organicmaps.wear.route

import android.os.Handler
import android.os.Looper
import android.util.Log
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import java.io.File
import java.io.IOException
import java.util.concurrent.Executors
import kotlin.math.roundToInt
import org.json.JSONArray
import org.json.JSONException
import org.json.JSONObject

/** The last workouts kept on the watch, a file each, as the watchOS app's: the oldest go. Main thread. */
internal class WorkoutHistory(private val dir: File) {
    /** The newest first; null while they are read. */
    var items by mutableStateOf<List<WorkoutSummary>?>(null)
        private set

    private val thread = Executors.newSingleThreadExecutor { Thread(it, "Workouts") }
    private val main = Handler(Looper.getMainLooper())

    // A workout saved before the others are read is known at once, they are still to be read.
    private var isLoading = false

    fun load() {
        if (isLoading) return
        isLoading = true
        thread.execute {
            val read = files().mapNotNull(::read)
            main.post { items = merged(items.orEmpty(), read) }
        }
    }

    /** On the disk on its thread; [onSaved] on the main thread once it is there. */
    fun save(summary: WorkoutSummary, onSaved: () -> Unit = {}) {
        items = listOf(summary) + items.orEmpty().take(MAX_COUNT - 1)
        thread.execute {
            try {
                dir.mkdirs()
                File(dir, "${summary.id}$EXTENSION").writeText(write(thinned(summary)))
                files().drop(MAX_COUNT).forEach(File::delete)
                main.post(onSaved)
            } catch (e: IOException) {
                Log.e(TAG, "The workout is not kept", e)
            }
        }
    }

    fun delete(summary: WorkoutSummary) {
        items = items?.filter { it.id != summary.id }
        thread.execute { File(dir, "${summary.id}$EXTENSION").delete() }
    }

    fun find(id: Long): WorkoutSummary? = items?.firstOrNull { it.id == id }

    /** Kept on the watch, read or not yet. */
    fun contains(id: Long): Boolean = find(id) != null || File(dir, "$id$EXTENSION").exists()

    // Called by their starts: the newest first.
    private fun files(): List<File> =
        dir.listFiles { file -> file.name.endsWith(EXTENSION) }.orEmpty().sortedByDescending {
            it.name.removeSuffix(EXTENSION).toLongOrNull() ?: 0
        }

    private fun read(file: File): WorkoutSummary? = try {
        read(file.readText())
    } catch (e: IOException) {
        Log.w(TAG, "Cannot read ${file.name}", e)
        null
    } catch (e: JSONException) {
        Log.w(TAG, "Cannot read ${file.name}", e)
        null
    }

    companion object {
        private const val TAG = "WorkoutHistory"
        private const val EXTENSION = ".json"
        const val MAX_COUNT = 30

        // Enough for the charts and the way on a watch's screen.
        private const val MAX_POINTS = 600

        fun merged(known: List<WorkoutSummary>, read: List<WorkoutSummary>): List<WorkoutSummary> =
            (known + read).distinctBy { it.id }.sortedByDescending { it.id }.take(MAX_COUNT)

        fun thinned(summary: WorkoutSummary): WorkoutSummary {
            val latLons = summary.track.latLons
            val starts = summary.track.starts.toSet()
            // The ends of every stretch stay: the track breaks at the same places.
            val points =
                (thinned((0 until latLons.size / 2).toList(), MAX_POINTS) + starts + starts.map { it - 1 })
                    .filter { it >= 0 && it < latLons.size / 2 }
                    .distinct()
                    .sorted()
            return summary.copy(
                samples = thinned(summary.samples, MAX_POINTS),
                track =
                    WorkoutSummary.Track(
                        FloatArray(points.size * 2) { latLons[points[it / 2] * 2 + it % 2] },
                        points.indices.filter { points[it] in starts }.toIntArray(),
                    ),
            )
        }

        // Evenly spread, with the last one.
        private fun <T> thinned(items: List<T>, count: Int): List<T> {
            if (items.size <= count) return items
            val step = (items.size - 1.0) / (count - 1)
            return List(count) { items[(it * step).roundToInt()] }
        }

        fun write(summary: WorkoutSummary): String {
            val samples = summary.samples
            val readings = summary.readings
            return JSONObject()
                .put("reached", summary.isReached)
                .put("free", summary.isFree)
                .put("name", summary.name)
                // Of no kind the watches have: kept so, and read back as the neutral entry.
                .put("type", summary.type?.name.orEmpty())
                .put("start", summary.startMillis)
                .put("end", summary.endMillis)
                .put("seconds", summary.seconds)
                .put("meters", summary.meters)
                .putOpt("ascent", summary.ascent)
                .putOpt("descent", summary.descent)
                .putOpt("averageHeartRate", readings.averageHeartRate)
                .putOpt("maxHeartRate", readings.maxHeartRate)
                .putOpt("steps", readings.steps)
                .putOpt("kcal", readings.kcal)
                .put("times", JSONArray(samples.map { it.seconds }))
                .put("distances", JSONArray(samples.map { it.meters }))
                .put("altitudes", JSONArray(samples.map { it.altitude ?: JSONObject.NULL }))
                .put("heartRates", JSONArray(samples.map { it.heartRate ?: JSONObject.NULL }))
                .put("track", JSONArray(summary.track.latLons.map { it.toDouble() }))
                .put("trackStarts", JSONArray(summary.track.starts.toList()))
                .put("laps", JSONArray(summary.laps.flatMap { listOf(it.meters, it.seconds) }))
                .toString()
        }

        fun read(text: String): WorkoutSummary {
            val json = JSONObject(text)
            val times = json.getJSONArray("times")
            val distances = json.getJSONArray("distances")
            val altitudes = json.getJSONArray("altitudes")
            val heartRates = json.getJSONArray("heartRates")
            val track = json.getJSONArray("track")
            // Older summaries: one stretch.
            val starts = json.optJSONArray("trackStarts")
            val laps = json.getJSONArray("laps")
            return WorkoutSummary(
                isReached = json.getBoolean("reached"),
                isFree = json.getBoolean("free"),
                name = json.getString("name"),
                type = RouteType.entries.firstOrNull { it.name == json.getString("type") },
                startMillis = json.getLong("start"),
                endMillis = json.getLong("end"),
                seconds = json.getDouble("seconds"),
                meters = json.getDouble("meters"),
                ascent = json.number("ascent"),
                descent = json.number("descent"),
                readings =
                    WorkoutSensors.Readings(
                        averageHeartRate = json.number("averageHeartRate"),
                        maxHeartRate = json.number("maxHeartRate"),
                        steps = json.number("steps")?.toLong(),
                        kcal = json.number("kcal"),
                    ),
                samples =
                    List(times.length()) {
                        Sample(
                            times.getDouble(it),
                            distances.getDouble(it),
                            altitudes.number(it),
                            heartRates.number(it),
                        )
                    },
                track =
                    WorkoutSummary.Track(
                        FloatArray(track.length()) { track.getDouble(it).toFloat() },
                        IntArray(starts?.length() ?: 0) { starts!!.getInt(it) },
                    ),
                laps = List(laps.length() / 2) { Lap(laps.getDouble(it * 2), laps.getDouble(it * 2 + 1)) },
            )
        }

        private fun JSONObject.number(key: String): Double? = if (isNull(key)) null else getDouble(key)

        private fun JSONArray.number(index: Int): Double? = if (isNull(index)) null else getDouble(index)
    }
}
