package app.organicmaps.wear.maps

/** Why a download failed: the codes of wearable::map_download::Failure, as MWMWatchDownloadFailure on watchOS. */
internal enum class DownloadFailure {
    NONE,
    NO_SPACE,
    NO_NETWORK,
    NOT_ON_SERVER,
    INTERRUPTED,
    ;

    val code: Int get() = ordinal

    companion object {
        fun of(code: Int): DownloadFailure = entries[code]
    }
}

/** What the answer to a download request brings: the codes of wearable::map_download::Answer. */
internal enum class DownloadAnswer {
    FAILS,
    FROM_START,
    CONTINUES,
    RESTART,
    ;

    companion object {
        fun of(code: Int): DownloadAnswer = entries[code]
    }
}

/** A failed download: why, the bytes to free for a full disk, and whether the core offers a retry. */
internal data class FailedDownload(val failure: DownloadFailure, val missingBytes: Long, val canRetry: Boolean)
