package app.organicmaps.wear.core

import android.annotation.SuppressLint
import android.content.Context

/** Names of the map's types in the app's language (types_strings.xml), for the core: WearPlatform.cpp calls it. */
internal object WearStrings {
    private lateinit var context: Context

    fun init(appContext: Context) {
        context = appContext
    }

    // The core names types by keys, as the phone's Utils.getLocalizedFeatureType.
    @SuppressLint("DiscouragedApi")
    @JvmStatic
    fun localizedType(type: String): String {
        val key = "type." + type.replace('-', '.').replace(':', '_')
        val id = context.resources.getIdentifier(key, "string", context.packageName)
        return if (id == 0) type else context.getString(id)
    }
}
