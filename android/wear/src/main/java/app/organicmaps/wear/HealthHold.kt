package app.organicmaps.wear

import android.util.Log
import app.organicmaps.wear.protocol.WearWorkout
import app.organicmaps.wear.protocol.gms.WearWorkoutDataMapCodec
import com.google.android.gms.wearable.DataMap
import java.io.File
import java.io.IOException

/**
 * The workouts that wait for the user's choice before they go to the phone's health data (review 2 P1-9): a file each,
 * so that a kill with the summary open loses nothing. Small files, main thread.
 */
internal class HealthHold(private val dir: File) {
    fun hold(workout: WearWorkout) {
        try {
            dir.mkdirs()
            val content = DataMap()
            WearWorkoutDataMapCodec.encode(content, workout)
            file(workout.startMillis).writeBytes(content.toByteArray())
        } catch (e: IOException) {
            Log.w(TAG, "The workout is not held", e)
        }
    }

    /** The workout held by its start, taken out; null for none. */
    fun take(id: Long): WearWorkout? {
        val file = file(id)
        if (!file.exists()) return null
        val workout = read(file)
        file.delete()
        return workout
    }

    /**
     * A summary is left. Its workout goes to the phone if it was held and kept; deleted, also later from the history,
     * the phone deletes what it may have written of it, with the setting off by now too.
     */
    fun left(id: Long, isDeleted: Boolean, send: (WearWorkout) -> Unit, delete: (Long) -> Unit) {
        val held = take(id)
        if (isDeleted) {
            if (held == null) delete(id)
        } else if (held != null) {
            send(held)
        }
    }

    /** All those held, taken out: a process killed before the choice left them. */
    fun takeAll(): List<WearWorkout> = dir
        .listFiles { file -> file.name.endsWith(EXTENSION) }
        .orEmpty()
        .mapNotNull { file -> read(file).also { file.delete() } }

    private fun read(file: File): WearWorkout? = try {
        WearWorkoutDataMapCodec.decode(DataMap.fromByteArray(file.readBytes()))
    } catch (e: IOException) {
        Log.w(TAG, "A held workout is not read", e)
        null
    }

    private fun file(id: Long) = File(dir, "$id$EXTENSION")

    private companion object {
        const val TAG = "HealthHold"
        const val EXTENSION = ".workout"
    }
}
