package app.organicmaps.wear.core

import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/** What the C++ side finds by name has a rule for R8: without one only the Release build fails, once it asks. */
class ReleaseRulesTest {
    private val rules = File("proguard-rules.pro").readText()
    private val native =
        File("src/main/cpp").walk().filter { it.extension == "cpp" }.joinToString("\n") { it.readText() }

    @Test
    fun methodsCalledFromNativeCodeAreKept() {
        val names = found("""Get(?:Static)?MethodID\([^"]*"(\w+)"""")
        assertTrue("$names", names.containsAll(listOf("localizedType", "measure", "onProgress", "onResults")))
        assertEquals(emptyList<String>(), names.filterNot { Regex("""\b$it\(""") in rules })
    }

    @Test
    fun classesFoundFromNativeCodeAreKept() {
        val names = found("""FindClass\("(app/organicmaps/[^"]+)"""").map { it.replace('/', '.') }
        assertTrue("$names", "app.organicmaps.wear.core.WearStrings" in names)
        assertEquals(emptyList<String>(), names.filterNot { "$it {" in rules })
    }

    private fun found(pattern: String) = Regex(pattern).findAll(native).map { it.groupValues[1] }.distinct().toList()
}
