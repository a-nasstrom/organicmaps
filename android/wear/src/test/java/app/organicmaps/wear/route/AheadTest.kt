package app.organicmaps.wear.route

import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.Locale
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class AheadTest {
    private val water = point(AheadKind.WATER, 300.0)
    private val peak = point(AheadKind.PEAK, 500.0)
    private val stop = point(AheadKind.STOP, 700.0)
    private val toilets = point(AheadKind.TOILETS, 900.0)
    private val hut = point(AheadKind.HUT, 1100.0)
    private val viewpoint = point(AheadKind.VIEWPOINT, 1300.0)
    private val finish = point(AheadKind.FINISH, 1500.0)
    private val all = listOf(water, peak, stop, toilets, hut, viewpoint, finish)

    /** The layout of WearRouter::FindAhead. */
    @Test
    fun readsThePoints() {
        val name = "Font de la Llacuna".toByteArray()
        val bytes =
            ByteBuffer
                .allocate(Int.SIZE_BYTES * 3 + name.size + Double.SIZE_BYTES * 3)
                .order(ByteOrder.LITTLE_ENDIAN)
                .putInt(1)
                .putInt(AheadKind.WATER.ordinal)
                .putInt(name.size)
                .put(name)
                .putDouble(42.5)
                .putDouble(1.5)
                .putDouble(300.0)
                .array()
        assertEquals(
            listOf(AheadPoint(AheadKind.WATER, "Font de la Llacuna", 42.5, 1.5, 300.0)),
            AheadPoint.readAll(bytes),
        )
        assertTrue(AheadPoint.readAll(ByteArray(0)).isEmpty())
    }

    @Test
    fun eachPlaceIsToldOnceAsItComesNear() {
        val ahead = Ahead(all)
        assertNull(ahead.cameNear(150.0))
        assertEquals(water, ahead.cameNear(210.0))
        assertNull(ahead.cameNear(220.0))
        assertEquals(peak, ahead.cameNear(405.0))
        // The stops have their own notice.
        assertNull(ahead.cameNear(650.0))
    }

    @Test
    fun aPlacePassedByAJumpIsNotTold() {
        val ahead = Ahead(all)
        assertNull(ahead.cameNear(700.0))
        assertNull(ahead.cameNear(280.0))
        assertEquals(toilets, ahead.cameNear(850.0))
    }

    @Test
    fun whatMattersMostComesAlongTheRoute() {
        assertEquals(listOf(water, peak, toilets, hut), Ahead(all).highlights(0.0))
        assertEquals(listOf(toilets, hut, viewpoint), Ahead(all).highlights(600.0))
        // Nothing of the map left: the next of the route.
        assertEquals(listOf(finish), Ahead(all).highlights(1400.0))
        assertEquals(listOf(stop), Ahead(listOf(stop, finish)).highlights(0.0))
    }

    @Test
    fun theVoiceSpeaksTheAppsLanguage() {
        val words = setOf("en", "ru", "pt", "pt-BR", "zh-Hans", "zh-Hant", "he", "id", "nb", "es", "es-MX")
        fun voice(tag: String) = VoiceGuide.voiceLocale(Locale.forLanguageTag(tag), words)
        assertEquals("ru", voice("ru-RU"))
        assertEquals("pt-BR", voice("pt-BR"))
        assertEquals("pt", voice("pt-PT"))
        assertEquals("es-MX", voice("es-MX"))
        assertEquals("zh-Hant", voice("zh-TW"))
        assertEquals("zh-Hant", voice("zh-Hant-HK"))
        assertEquals("zh-Hans", voice("zh-CN"))
        assertEquals("he", voice("iw-IL"))
        assertEquals("id", voice("in-ID"))
        assertEquals("nb", voice("no-NO"))
        // No words for it: English.
        assertEquals("en", voice("is-IS"))
    }

    private fun point(kind: AheadKind, meters: Double) = AheadPoint(kind, "", 42.5, 1.5, meters)
}
