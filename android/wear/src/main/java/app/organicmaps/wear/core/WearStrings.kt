package app.organicmaps.wear.core

import android.annotation.SuppressLint
import android.content.Context
import java.text.DecimalFormatSymbols
import java.util.Locale

/**
 * Names of the map's types (types_strings.xml), units and number separators in the app's language, for the core:
 * WearPlatform.cpp calls it.
 */
internal object WearStrings {
    private lateinit var context: Context

    fun init(appContext: Context) {
        context = appContext
    }

    // The core names types by keys, as the phone's Utils.getLocalizedFeatureType.
    @JvmStatic
    fun localizedType(type: String): String = string("type." + type.replace('-', '.').replace(':', '_')) ?: type

    /** The core's short strings by their keys: the units of distances and heights. */
    @JvmStatic
    fun localizedString(key: String): String = string(key) ?: key

    /** The decimal separator, then the grouping one in the next line: in the core either may be of several bytes. */
    @JvmStatic
    fun numberSeparators(language: String): String {
        val symbols = DecimalFormatSymbols.getInstance(Locale.forLanguageTag(language))
        return "${symbols.decimalSeparator}\n${symbols.groupingSeparator}"
    }

    @SuppressLint("DiscouragedApi")
    private fun string(key: String): String? {
        val id = context.resources.getIdentifier(key, "string", context.packageName)
        return if (id == 0) null else context.getString(id)
    }
}
