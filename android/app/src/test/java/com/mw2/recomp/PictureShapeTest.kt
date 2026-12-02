package com.mw2.recomp

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

/**
 * Settings, Graphics, Advanced, "Picture shape" (docs/gameplay.md#picture-shape):
 * what a run is given, that 16:9 is the default and a title without the 4:3
 * mode is never given it, how Fill screen shapes the surface, and that the
 * row and its text are in the app and in every language.
 *
 * The app is built once per game and a run's title is chosen at run time, so
 * where the run is given the switch is checked in the source, as
 * UnlockSwitchTest does: the line stands directly in its function, which this
 * source formats with eight spaces.
 */
class PictureShapeTest {

    private val sources = File("src/main/java/com/mw2/recomp")
    private val resources = File("src/main/res")

    private fun only(file: File, text: String): String {
        val lines = file.readLines().filter { it.contains(text) }
        assertEquals("${file.name}: lines with $text", 1, lines.size)
        return lines.single()
    }

    @Test
    fun fourThreeIsOneAndWideIsLeftUnset() {
        assertEquals(listOf("MW2_PICTURE_43" to "1"), PictureShape.forRun(PictureShape.FOUR_THREE, offered = true))
        // Empty is unset to the runtime (runtime/env.h): the 16:9 path as it always was.
        assertEquals(listOf("MW2_PICTURE_43" to ""), PictureShape.forRun(PictureShape.WIDE, offered = true))
    }

    @Test
    fun aTitleWithoutTheModeIsNeverGivenIt() {
        assertEquals(listOf("MW2_PICTURE_43" to ""), PictureShape.forRun(PictureShape.FOUR_THREE, offered = false))
        assertEquals(16f / 9f, PictureShape.surfaceAspect(PictureShape.FOUR_THREE, offered = false), 0f)
    }

    @Test
    fun fillScreenStretchesThePicturesOwnShape() {
        assertEquals(16f / 9f, PictureShape.surfaceAspect(PictureShape.WIDE, offered = true), 0f)
        assertEquals(4f / 3f, PictureShape.surfaceAspect(PictureShape.FOUR_THREE, offered = true), 0f)
    }

    @Test
    fun sixteenByNineIsTheDefault() {
        assertEquals(0, PictureShape.WIDE)
        val prefs = File(sources, "Prefs.kt").readText()
        val getter = Regex("""var pictureShape: Int\s+get\(\) = if \(!Title\.hasPictureShape\) PictureShape\.WIDE\s+else store\.getInt\(KEY_PICTURE_SHAPE, (\S+?)\)""")
        assertEquals("PictureShape.WIDE", getter.find(prefs)?.groupValues?.get(1))
    }

    @Test
    fun theRunIsGivenTheSwitchWhateverTheTitle() {
        val activity = File(sources, "GameActivity.kt")
        val line = only(activity, "PictureShape.forRun(")
        assertEquals("under no condition on the title", 8, line.length - line.trimStart().length)
        assertTrue(line, line.contains("prefs.pictureShape, Title.hasPictureShape"))
        // Nothing else writes the switch its own way.
        val others = sources.listFiles().orEmpty().filter { it.name != "PictureShape.kt" }
            .flatMap { it.readLines() }.filter { it.contains("\"MW2_PICTURE_43\"") }
        assertTrue(others.toString(), others.isEmpty())
    }

    @Test
    fun theRowIsInAdvancedAndBound() {
        val layout = File(resources, "layout/activity_settings.xml").readText()
        val advanced = layout.substringAfter("android:id=\"@+id/page_graphics_advanced\"").substringBefore("<!-- CONTROLS -->")
        for (id in listOf("picture_shape_label", "picture_shape", "picture_shape_hint")) {
            assertTrue(id, advanced.contains("android:id=\"@+id/$id\""))
        }
        val settings = File(sources, "SettingsActivity.kt").readText()
        assertTrue(settings.contains("prefs.pictureShape = value"))
        assertTrue(settings.contains("pictureShape.progress = prefs.pictureShape"))
    }

    @Test
    fun theTextIsInEveryLanguage() {
        val languages = resources.listFiles { file -> file.name.startsWith("values-") && File(file, "strings.xml").isFile }
            .orEmpty().sortedBy { it.name }
        assertEquals(languages.map { it.name }.toString(), 13, languages.size)
        val english = File(resources, "values/strings.xml").readText()
        for (name in listOf("picture_shape", "picture_shape_hint")) {
            val entry = Regex("""<string name="$name">([^<]+)</string>""")
            val original = entry.find(english)?.groupValues?.get(1)
            assertTrue(name, !original.isNullOrBlank())
            for (language in languages) {
                val text = entry.find(File(language, "strings.xml").readText())?.groupValues?.get(1)
                assertTrue("${language.name}: $name", !text.isNullOrBlank())
                assertFalse("${language.name}: $name is the English", text == original)
            }
        }
        // The title takes its value after ": " (SettingsActivity.colorValues), and the ratios are not translated.
        assertTrue(english.contains("<string name=\"picture_shape\">Picture shape: %1\$s</string>"))
        assertTrue(english.contains("<string name=\"picture_shape_16_9\" translatable=\"false\">16:9</string>"))
        assertTrue(english.contains("<string name=\"picture_shape_4_3\" translatable=\"false\">4:3</string>"))
    }
}
