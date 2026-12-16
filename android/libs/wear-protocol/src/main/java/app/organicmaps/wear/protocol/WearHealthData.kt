package app.organicmaps.wear.protocol

/** Wire contract of the workouts saved to the phone's health data: the watch asks for it, the phone writes them. */
object WearHealthData {
    /** An item a workout, named by its start, kept until the phone has written it. */
    const val PATH_WORKOUTS = "/organicmaps/workouts"

    /** The phone's answer whether it may write. */
    const val PATH_ACCESS = "/organicmaps/health/access"

    /** Opened on the phone by the watch: asks the user for the access. */
    const val ASK_URI = "organicmaps-wear://health"

    // Bump only for incompatible changes, as WearNavigationData.VERSION.
    const val VERSION = 1

    const val KEY_VERSION = "version"
    const val KEY_WORKOUT = "workout"
    const val KEY_ALLOWED = "allowed"

    /** Makes the same answer given again another item. */
    const val KEY_ANSWERED_AT = "answered_at"
}
