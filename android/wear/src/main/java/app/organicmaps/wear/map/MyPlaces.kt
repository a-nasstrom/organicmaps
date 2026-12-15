package app.organicmaps.wear.map

import android.util.AtomicFile
import android.util.Log
import java.io.File
import java.io.IOException
import kotlin.math.abs
import org.json.JSONArray
import org.json.JSONException
import org.json.JSONObject

/**
 * The places saved on the watch with the heart, as the phone's "Save" of a place: My places of the watchOS app
 * (WatchLibrary.myPlacesId), shown on the map as hearts. Kept in a file of the app; sending them to the phone comes
 * with the phone link (step W5).
 */
internal class MyPlaces(dir: File) {
    data class Place(val name: String, val lat: Double, val lon: Double) {
        fun isAt(lat: Double, lon: Double) = abs(this.lat - lat) < SAME && abs(this.lon - lon) < SAME
    }

    private val file = AtomicFile(File(dir, "my_places.json"))

    var places: List<Place> = load()
        private set

    fun isSaved(lat: Double, lon: Double): Boolean = places.any { it.isAt(lat, lon) }

    fun save(name: String, lat: Double, lon: Double) {
        places = places + Place(name, lat, lon)
        store()
    }

    fun unsave(lat: Double, lon: Double) {
        places = places.filterNot { it.isAt(lat, lon) }
        store()
    }

    private fun load(): List<Place> = try {
        val array = JSONArray(String(file.readFully(), Charsets.UTF_8))
        List(array.length()) {
            val place = array.getJSONObject(it)
            Place(place.getString(NAME), place.getDouble(LAT), place.getDouble(LON))
        }
    } catch (_: IOException) {
        emptyList()
    } catch (e: JSONException) {
        // A file the app cannot read must not stop the map from opening.
        Log.e(TAG, "Cannot read places", e)
        emptyList()
    }

    private fun store() {
        val array = JSONArray()
        places.forEach { array.put(JSONObject().put(NAME, it.name).put(LAT, it.lat).put(LON, it.lon)) }
        val stream = file.startWrite()
        try {
            stream.write(array.toString().toByteArray(Charsets.UTF_8))
            file.finishWrite(stream)
        } catch (e: IOException) {
            file.failWrite(stream)
            Log.e(TAG, "Cannot save places", e)
        }
    }

    private companion object {
        const val TAG = "MyPlaces"
        const val NAME = "name"
        const val LAT = "lat"
        const val LON = "lon"

        // WatchLibrary.isSame: about 10 cm.
        const val SAME = 1e-6
    }
}
