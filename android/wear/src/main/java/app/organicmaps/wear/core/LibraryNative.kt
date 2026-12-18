package app.organicmaps.wear.core

/** The lists of the phone read by the core, and the phone's link to a place. */
internal object LibraryNative {
    init {
        System.loadLibrary("organicmaps_wear")
    }

    /** A list from KML text, see Collection.read; empty for what is not KML. */
    @JvmStatic
    external fun nativeReadKml(kml: ByteArray): ByteArray

    @JvmStatic
    external fun nativeShareUrl(lat: Double, lon: Double, zoom: Double, name: String): String
}
