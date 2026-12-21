package app.organicmaps.wear.maps

import android.content.Context
import app.organicmaps.wear.core.CatalogNative
import java.io.File
import java.util.UUID

/**
 * The partial files of downloads, named by the core (MapsCatalog::GetPartialName: the download id with the version and
 * the size of its file, so that a part of another catalog's file is never continued), as the resume data on watchOS.
 * A kept one, "<name>.part", lasts between attempts and launches. While a worker downloads, it writes its own file,
 * "<name>.<work id>.part", into which it takes the kept one by a rename: a worker cancelled late never writes into the
 * file of the download that followed. These call the core: off the main thread.
 */
internal object PartialFiles {
    private const val DIR = "MapDownloads"
    private const val PART = ".part"

    // The own file of a download the catalog does not have: never kept.
    private const val UNKNOWN = "unknown"

    private fun dir(context: Context) = File(context.cacheDir, DIR).apply { mkdirs() }

    /** The kept partial file of a download; null for an id the catalog does not have. */
    fun kept(context: Context, id: String): File? =
        CatalogNative.nativePartialName(id).takeIf { it.isNotEmpty() }?.let { File(dir(context), it + PART) }

    /** A worker's own file, with the kept partial file taken into it when there is one. */
    fun claim(context: Context, id: String, work: UUID): File {
        val name = CatalogNative.nativePartialName(id).ifEmpty { UNKNOWN }
        val own = File(dir(context), "$name.$work$PART")
        val kept = File(dir(context), name + PART)
        // A rename is atomic: of two workers, one takes it.
        if (!own.exists() && name != UNKNOWN && kept.exists()) kept.renameTo(own)
        return own
    }

    /** A worker's own file at its end: kept to be continued, or deleted. */
    fun release(context: Context, id: String, own: File, keep: Boolean) {
        val kept = kept(context, id)
        if (keep && kept != null && own.length() > 0) {
            kept.delete()
            if (own.renameTo(kept)) return
        }
        own.delete()
    }

    /** The bytes the kept partial files hold, by download id: a download needs only the rest. */
    fun keptBytes(context: Context): Map<String, Long> = dir(context)
        .listFiles()
        .orEmpty()
        .filter { it.name.endsWith(PART) && ownParts(it.name) == null }
        .mapNotNull { file -> downloadId(file.name.removeSuffix(PART))?.let { it to file.length() } }
        .toMap()

    /**
     * After a launch, once the works going on are known: the own files of workers that are gone become kept files; kept
     * files of another catalog's files, and files of an older scheme, are deleted. Returns the downloads whose kept
     * files no work continues, to be offered to continue.
     */
    fun clean(context: Context, activeWorks: Set<UUID>, activeIds: Set<String>): List<String> {
        val dir = dir(context)
        keepStoppedWorks(dir, activeWorks)
        return offerKept(dir, activeIds)
    }

    // A work's own file with no work running: kept as the map's partial file when there is none, else deleted.
    private fun keepStoppedWorks(dir: File, activeWorks: Set<UUID>) {
        for (file in dir.listFiles().orEmpty()) {
            val (name, work) = ownParts(file.name) ?: continue
            if (work !in activeWorks) {
                val kept = File(dir, name + PART)
                if (name == UNKNOWN || kept.exists() || !file.renameTo(kept)) file.delete()
            }
        }
    }

    // The kept partial files of maps not downloading: offered; any other file deleted.
    private fun offerKept(dir: File, activeIds: Set<String>): List<String> {
        val offered = ArrayList<String>()
        for (file in dir.listFiles().orEmpty().filter { ownParts(it.name) == null }) {
            val id = if (file.name.endsWith(PART)) downloadId(file.name.removeSuffix(PART)) else null
            when {
                id == null -> file.delete()
                id !in activeIds -> offered.add(id)
            }
        }
        return offered
    }

    private fun downloadId(name: String): String? =
        CatalogNative.nativePartialDownloadId(name).takeIf { it.isNotEmpty() }

    // The partial name and the work of a worker's own file; null for another file.
    private fun ownParts(fileName: String): Pair<String, UUID>? {
        if (!fileName.endsWith(PART)) return null
        val stem = fileName.removeSuffix(PART)
        val dot = stem.lastIndexOf('.')
        if (dot <= 0) return null
        val work = runCatching { UUID.fromString(stem.substring(dot + 1)) }.getOrNull() ?: return null
        return stem.substring(0, dot) to work
    }
}
