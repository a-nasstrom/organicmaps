package app.organicmaps.wear.protocol.gms

import app.organicmaps.wear.protocol.WearActivity
import app.organicmaps.wear.protocol.WearHealthData
import app.organicmaps.wear.protocol.WearWorkout
import com.google.android.gms.wearable.DataMap
import kotlin.math.roundToInt

/** Encodes and decodes a workout; its bytes go as an asset, as a long way is more than an item may have. */
object WearWorkoutDataMapCodec {
    private const val KEY_START = "start"
    private const val KEY_END = "end"
    private const val KEY_ACTIVITY = "activity"
    private const val KEY_TITLE = "title"
    private const val KEY_METERS = "meters"
    private const val KEY_ASCENT = "ascent"
    private const val KEY_KCAL = "kcal"
    private const val KEY_STEPS = "steps"
    private const val KEY_ROUTE_TIMES = "route_times"
    private const val KEY_ROUTE_LAT_LONS = "route_lat_lons"
    private const val KEY_ROUTE_ALTITUDES = "route_altitudes"
    private const val KEY_HEART_TIMES = "heart_times"
    private const val KEY_HEART_RATES = "heart_rates"
    private const val KEY_PAUSES = "pauses"

    fun encode(dataMap: DataMap, workout: WearWorkout) {
        dataMap.putInt(WearHealthData.KEY_VERSION, WearHealthData.VERSION)
        dataMap.putLong(KEY_START, workout.startMillis)
        dataMap.putLong(KEY_END, workout.endMillis)
        dataMap.putString(KEY_ACTIVITY, workout.activity.name)
        dataMap.putString(KEY_TITLE, workout.title)
        dataMap.putDouble(KEY_METERS, workout.meters)
        workout.ascent?.let { dataMap.putDouble(KEY_ASCENT, it) }
        workout.kcal?.let { dataMap.putDouble(KEY_KCAL, it) }
        workout.steps?.let { dataMap.putLong(KEY_STEPS, it) }
        val route = workout.route
        dataMap.putLongArray(KEY_ROUTE_TIMES, LongArray(route.size) { route[it].millis })
        // Within half a meter, as the watch's core keeps its ways.
        dataMap.putFloatArray(
            KEY_ROUTE_LAT_LONS,
            FloatArray(route.size * 2) { (if (it % 2 == 0) route[it / 2].lat else route[it / 2].lon).toFloat() },
        )
        dataMap.putFloatArray(
            KEY_ROUTE_ALTITUDES,
            FloatArray(route.size) { route[it].altitude?.toFloat() ?: Float.NaN },
        )
        val rates = workout.heartRates
        dataMap.putLongArray(KEY_HEART_TIMES, LongArray(rates.size) { rates[it].millis })
        dataMap.putFloatArray(KEY_HEART_RATES, FloatArray(rates.size) { rates[it].beatsPerMinute.toFloat() })
        dataMap.putLongArray(
            KEY_PAUSES,
            LongArray(workout.pauses.size * 2) {
                val (from, to) = workout.pauses[it / 2]
                if (it % 2 == 0) from else to
            },
        )
    }

    /** Null for another protocol version, an activity not known here or a malformed payload. */
    fun decode(dataMap: DataMap): WearWorkout? {
        if (dataMap.getInt(WearHealthData.KEY_VERSION, -1) != WearHealthData.VERSION) return null
        val activity = WearActivity.entries.find { it.name == dataMap.getString(KEY_ACTIVITY) } ?: return null
        val start = dataMap.getLong(KEY_START)
        val end = dataMap.getLong(KEY_END)
        val route = route(dataMap)
        if (start <= 0 || end <= start || route == null) return null
        return WearWorkout(
            startMillis = start,
            endMillis = end,
            activity = activity,
            title = dataMap.getString(KEY_TITLE).orEmpty(),
            meters = dataMap.getDouble(KEY_METERS),
            ascent = if (dataMap.containsKey(KEY_ASCENT)) dataMap.getDouble(KEY_ASCENT) else null,
            kcal = if (dataMap.containsKey(KEY_KCAL)) dataMap.getDouble(KEY_KCAL) else null,
            steps = if (dataMap.containsKey(KEY_STEPS)) dataMap.getLong(KEY_STEPS) else null,
            route = route,
            heartRates = heartRates(dataMap),
            pauses = dataMap.getLongArray(KEY_PAUSES)?.toList().orEmpty().chunked(2) { (from, to) -> from to to },
        )
    }

    private fun route(dataMap: DataMap): List<WearWorkout.Position>? {
        val times = dataMap.getLongArray(KEY_ROUTE_TIMES) ?: return null
        val latLons = dataMap.getFloatArray(KEY_ROUTE_LAT_LONS) ?: return null
        val altitudes = dataMap.getFloatArray(KEY_ROUTE_ALTITUDES) ?: return null
        if (latLons.size != times.size * 2 || altitudes.size != times.size) return null
        return times.indices.map { i ->
            WearWorkout.Position(
                times[i],
                latLons[i * 2].toDouble(),
                latLons[i * 2 + 1].toDouble(),
                altitudes[i].takeUnless { it.isNaN() }?.toDouble(),
            )
        }
    }

    private fun heartRates(dataMap: DataMap): List<WearWorkout.HeartRate> {
        val times = dataMap.getLongArray(KEY_HEART_TIMES) ?: return emptyList()
        val rates = dataMap.getFloatArray(KEY_HEART_RATES) ?: return emptyList()
        return times.zip(rates.asIterable()) { millis, rate -> WearWorkout.HeartRate(millis, rate.roundToInt()) }
    }
}
