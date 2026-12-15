package app.organicmaps.wear.map

import androidx.test.core.app.ApplicationProvider
import app.organicmaps.wear.maps.Catalog
import app.organicmaps.wear.maps.CatalogNode
import app.organicmaps.wear.ui.PlaceTexts
import java.io.ByteArrayOutputStream
import java.io.File
import java.nio.ByteBuffer
import java.nio.ByteOrder
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class PlaceTest {
    @Test
    fun placeInfoReadsTheCoreLayout() {
        val bytes =
            Bytes()
                .str("Dos Caçadors")
                .str("Two Hunters")
                .str("Restaurant • Bar")
                .str("Catalan")
                .str("Mo-Sa 12:00-23:00")
                .int(2)
                .str("+376 1")
                .str("+376 2")
                .str("Operator")
                .str("1")
                .str("Wheelchair accessible")
                .byte(WIFI)
                .byte(1)
                .str("1023")
                .str("A place")
                .str("<p>Wiki</p>")
                .array()
        val info = PlaceInfo.read(bytes)!!
        assertEquals("Dos Caçadors", info.title)
        assertEquals("Two Hunters", info.secondaryTitle)
        assertEquals("Restaurant • Bar", info.types)
        assertEquals("Mo-Sa 12:00-23:00", info.openingHours)
        assertEquals(listOf("+376 1", "+376 2"), info.phones)
        assertEquals("Wheelchair accessible", info.wheelchair)
        assertEquals(true, info.hasInternet)
        assertTrue(info.hasAtm)
        assertEquals(1023.0, info.elevation!!, 0.0)
        assertEquals("<p>Wiki</p>", info.wikiDescription)
    }

    @Test
    fun unknownInternetAndHeightAreNull() {
        val bytes = Bytes().strs(5).int(0).strs(3).byte(0).byte(0).strs(3).array()
        val info = PlaceInfo.read(bytes)!!
        assertNull(info.hasInternet)
        assertNull(info.elevation)
        assertNull(PlaceInfo.read(ByteArray(0)))
    }

    @Test
    fun missingMapReadsTheCoreLayout() {
        val size = ByteBuffer.allocate(8).order(ByteOrder.LITTLE_ENDIAN).putDouble(61_865_984.0).array()
        val bytes = Bytes().byte(1).str("Spain_Catalonia_Lleida").str("Lleida Province").array() + size
        assertEquals(MissingMap("Spain_Catalonia_Lleida", "Lleida Province", 61_865_984L), MissingMap.read(bytes))
        assertNull(MissingMap.read(byteArrayOf(0)))
    }

    @Test
    fun catalogNodesReadTheCoreLayout() {
        fun double(value: Double) = ByteBuffer.allocate(8).order(ByteOrder.LITTLE_ENDIAN).putDouble(value).array()
        val bytes =
            Bytes().int(2).str("Spain").str("Spain").byte(0).array() + double(1.6e9) + Bytes().int(59).array() +
                Bytes().str("Monaco").str("Monaco").byte(1).array() + double(1_123_807.0) + Bytes().int(1).array()
        assertEquals(
            listOf(
                CatalogNode("Spain", "Spain", isMap = false, sizeBytes = 1_600_000_000L, mapsCount = 59),
                CatalogNode("Monaco", "Monaco", isMap = true, sizeBytes = 1_123_807L, mapsCount = 1),
            ),
            Catalog.readNodes(bytes),
        )
        assertTrue(Catalog.readNodes(Bytes().int(0).array()).isEmpty())
    }

    @Test
    fun foundPlacesReadTheCoreLayout() {
        fun double(value: Double) = ByteBuffer.allocate(8).order(ByteOrder.LITTLE_ENDIAN).putDouble(value).array()
        val bytes =
            Bytes().int(1).str("Papanico").str("Restaurant").str("Avinguda del Princep Benlloch, 4").array() +
                double(42.507) + double(1.5212) + Bytes().byte(1).byte(1).array()
        assertEquals(
            listOf(
                FoundPlace("Papanico", "Restaurant", "Avinguda del Princep Benlloch, 4", 42.507, 1.5212, true, true),
            ),
            FoundPlace.read(bytes),
        )
    }

    @Test
    fun weekRowsWithShifts() {
        // Monday to Friday with a break, Saturday closed, Sunday all day.
        val rows = OpeningHours.readWeek(intArrayOf(2, 6, 0, 2, 540, 780, 840, 1080, 7, 7, 0, 0, 1, 1, 1, 0))
        assertEquals(3, rows.size)
        assertEquals(OpeningHours.Row(2, 6, false, listOf(540 to 780, 840 to 1080)), rows[0])
        assertEquals(OpeningHours.Row(7, 7, false, emptyList()), rows[1])
        assertEquals(OpeningHours.Row(1, 1, true, emptyList()), rows[2])
        assertTrue(OpeningHours.readWeek(IntArray(0)).isEmpty())
    }

    @Test
    fun wikipediaHtmlBecomesLines() {
        val html =
            "<p>Andorra la Vella is the <b>capital</b> &amp; largest town.</p><p></p>" +
                "<p>It is 1023&nbsp;m high.</p>"
        assertEquals("Andorra la Vella is the capital & largest town.\nIt is 1023 m high.", PlaceTexts.plainText(html))
        assertEquals("", PlaceTexts.plainText(""))
    }

    @Test
    fun intervalsInHoursAndMinutes() {
        val context = ApplicationProvider.getApplicationContext<android.content.Context>()
        assertEquals("45 min", PlaceTexts.interval(context, 45))
        assertEquals("2 h 5 min", PlaceTexts.interval(context, 125))
    }

    @Test
    fun myPlacesAreKeptInTheFile() {
        val dir = File(ApplicationProvider.getApplicationContext<android.content.Context>().filesDir, "places-test")
        dir.deleteRecursively()
        val places = MyPlaces(dir)
        assertTrue(places.places.isEmpty())
        places.save("Café", 42.5, 1.52)
        places.save("Peak", 42.6, 1.6)
        assertTrue(places.isSaved(42.5 + 1e-7, 1.52))
        places.unsave(42.6, 1.6)

        val again = MyPlaces(dir)
        assertEquals(listOf(MyPlaces.Place("Café", 42.5, 1.52)), again.places)
        assertFalse(again.isSaved(42.6, 1.6))
    }

    // The core's little-endian layout of WearMap.cpp's Writer.
    private class Bytes {
        private val out = ByteArrayOutputStream()

        fun int(value: Int) = apply {
            out.write(ByteBuffer.allocate(4).order(ByteOrder.LITTLE_ENDIAN).putInt(value).array())
        }

        fun byte(value: Int) = apply { out.write(value) }

        fun str(value: String) = apply {
            val utf8 = value.toByteArray(Charsets.UTF_8)
            int(utf8.size)
            out.write(utf8)
        }

        fun strs(count: Int) = apply { repeat(count) { str("") } }

        fun array(): ByteArray = out.toByteArray()
    }

    private companion object {
        // feature::Internet::Wlan.
        const val WIFI = 1
    }
}
