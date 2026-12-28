package app.organicmaps.wear.map

import android.graphics.Bitmap
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class TileCacheTest {
    private val cache = TileCache()
    private val bitmap = Bitmap.createBitmap(1, 1, Bitmap.Config.ARGB_8888)

    private fun add(columns: IntRange) = columns.forEach { cache[TileKey(it, 0, ZOOM)] = bitmap }

    private fun columns() = cache.keys().toList().chunked(3).map { it.first() }

    @Test
    fun dropsTheOldest() {
        add(1..30)
        assertEquals((7..30).toList(), columns())
    }

    @Test
    fun keepsAllThatAreNeeded() {
        val needed = (1..40).map { TileKey(it, 0, ZOOM) }
        cache.keep(needed)
        add(1..40)
        assertEquals(40, columns().size)
    }

    @Test
    fun shrinksBackOnceFewerAreNeeded() {
        cache.keep((1..40).map { TileKey(it, 0, ZOOM) })
        add(1..40)
        cache.keep(listOf(TileKey(1, 0, ZOOM)))
        add(41..41)
        assertEquals(24, columns().size)
        assertTrue(columns().containsAll(listOf(1, 41)))
    }

    private companion object {
        const val ZOOM = 15
    }
}
