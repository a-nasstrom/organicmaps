package app.organicmaps.wear.ui

import android.content.Context
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import org.json.JSONArray
import org.json.JSONException

/** The last queries typed or dictated, the newest first, as the phone's search history (AppModel.searchHistory). */
internal class SearchHistory(context: Context) {
    private val prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)

    var queries by mutableStateOf(load())
        private set

    fun remember(query: String) {
        queries = (listOf(query) + queries.filter { it != query }).take(MAX_COUNT)
        prefs.edit().putString(KEY, JSONArray(queries).toString()).apply()
    }

    private fun load(): List<String> = try {
        val array = JSONArray(prefs.getString(KEY, "[]"))
        List(array.length()) { array.getString(it) }
    } catch (_: JSONException) {
        emptyList()
    }

    private companion object {
        const val PREFS = "search"
        const val KEY = "history"
        const val MAX_COUNT = 10
    }
}
