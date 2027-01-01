package app.organicmaps.sdk.wear

/** The app on the watch, as the phone knows it. Called on the main thread, answers there. */
interface WearWatchApp {
    /** Whether a paired watch has the app, in reach now or not. */
    fun isInstalled(onAnswer: (Boolean) -> Unit)

    /** Brings its map to the front on the watches in reach, as it is there. */
    fun openMap()
}
