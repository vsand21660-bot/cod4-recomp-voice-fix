package com.mw2.recomp

import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode
import java.io.File
import kotlin.math.abs

/**
 * The popup's picture (AchievementToast), drawn here with Android's own text
 * layout and bitmaps (Robolectric's native graphics): that it comes out at
 * the size the runtime expects whatever the texts are, with long names and
 * right-to-left texts, and that a right-to-left box is turned over.
 */
@RunWith(RobolectricTestRunner::class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(sdk = [34])
class AchievementToastTest {
    private val h = AchievementToast.HEIGHT
    private val icon = Bitmap.createBitmap(64, 64, Bitmap.Config.ARGB_8888).also { Canvas(it).drawColor(Color.rgb(230, 20, 20)) }

    private fun red(pixel: Int) = Color.red(pixel) > 180 && Color.green(pixel) < 80 && Color.blue(pixel) < 80

    private fun inBounds(b: Bitmap) {
        assertEquals(h, b.height)
        assertTrue("width ${b.width}", b.width >= (h * AchievementToast.LEAST_HEIGHTS).toInt() - 1)
        assertTrue("width ${b.width}", b.width <= (h * AchievementToast.MOST_HEIGHTS).toInt())
        assertEquals(0, b.width % 2)
    }

    /** Pixels nearly white: the name's letters, which nothing else in the box is. */
    private fun whites(b: Bitmap, fromX: Int, toX: Int, fromY: Int, toY: Int): Int {
        var count = 0
        for (y in fromY until toY) for (x in fromX until toX) {
            val p = b.getPixel(x, y)
            if (Color.red(p) > 235 && Color.green(p) > 235 && Color.blue(p) > 235) count++
        }
        return count
    }

    @Test
    fun anOrdinaryPopupIsABoxWithItsIconAtTheStartAndItsNameInWhite() {
        val b = AchievementToast.compose("Achievement unlocked", "Hat Trick", 25, icon, rtl = false)
        inBounds(b)
        // The icon's middle, at the left; the corners of the box are clear.
        val pad = h * 0.14f
        val side = h - 2 * pad
        assertTrue(red(b.getPixel((pad + side / 2).toInt(), h / 2)))
        assertEquals(0, Color.alpha(b.getPixel(0, 0)))
        assertEquals(0, Color.alpha(b.getPixel(b.width - 1, h - 1)))
        // The box is dark and nearly opaque inside, as the runtime lays it over the game.
        val inside = b.getPixel(b.width - 4 - (h * 0.1f).toInt(), h - 1 - (h * 0.05f).toInt())
        assertTrue(Color.alpha(inside) in 200..255)
        assertTrue(Color.red(inside) < 80)
        // The name is drawn: white letters in its row to the right of the icon.
        assertTrue(whites(b, (pad + side).toInt(), b.width, (h * 0.55f).toInt(), (h * 0.9f).toInt()) > 40)
    }

    @Test
    fun theGamerscoreIsGreenAtTheEndOfTheFirstLine() {
        val with = AchievementToast.compose("Achievement unlocked", "Hat Trick", 25, icon, rtl = false)
        val without = AchievementToast.compose("Achievement unlocked", "Hat Trick", 0, icon, rtl = false)
        fun greens(b: Bitmap): Int {
            var n = 0
            for (y in 0 until h) for (x in b.width / 2 until b.width) {
                val p = Color.valueOf(b.getPixel(x, y))
                if (p.green() > 0.7f && p.red() < 0.7f && p.blue() < 0.5f) n++
            }
            return n
        }
        assertTrue(greens(with) > 30)
        assertEquals(0, greens(without))
    }

    @Test
    fun aRightToLeftBoxIsTurnedOver() {
        val ltr = AchievementToast.compose("Achievement unlocked", "Hat Trick", 25, icon, rtl = false)
        val rtl = AchievementToast.compose("Achievement unlocked", "Hat Trick", 25, icon, rtl = true)
        inBounds(rtl)
        assertEquals(ltr.width, rtl.width)
        val pad = h * 0.14f
        val side = h - 2 * pad
        // The icon at the right end, none at the left.
        assertTrue(red(rtl.getPixel((rtl.width - pad - side / 2).toInt(), h / 2)))
        assertTrue(!red(rtl.getPixel((pad + side / 2).toInt(), h / 2)))
        assertTrue(!red(ltr.getPixel((ltr.width - pad - side / 2).toInt(), h / 2)))
        // The name's letters, which start at the icon's side, and the score at the far end.
        val ltrLeft = whites(ltr, 0, ltr.width / 2, (h * 0.55f).toInt(), (h * 0.9f).toInt())
        val rtlRight = whites(rtl, rtl.width / 2, rtl.width, (h * 0.55f).toInt(), (h * 0.9f).toInt())
        assertTrue(ltrLeft > 20)
        assertTrue(rtlRight > 20)
    }

    @Test
    fun arabicTextsInARightToLeftBoxAreDrawn() {
        val b = AchievementToast.compose("تم فتح الإنجاز", "الهدف الأول", 10, icon, rtl = true)
        inBounds(b)
        val pad = h * 0.14f
        val side = h - 2 * pad
        assertTrue(whites(b, 0, (b.width - pad - side).toInt(), (h * 0.55f).toInt(), (h * 0.9f).toInt()) > 40)
        // Not the same picture as the same texts turned the other way.
        val other = AchievementToast.compose("تم فتح الإنجاز", "الهدف الأول", 10, icon, rtl = false)
        assertTrue(!AchievementToast.pixels(b).contentEquals(AchievementToast.pixels(other)))
    }

    @Test
    fun aNameInAnotherScriptInsideARightToLeftBoxIsDrawn() {
        // The console's list has no Arabic: its names are English, in an Arabic app.
        val b = AchievementToast.compose("تم فتح الإنجاز", "Hat Trick: Three in One Game", 15, icon, rtl = true)
        inBounds(b)
        assertTrue(whites(b, 0, b.width, (h * 0.55f).toInt(), (h * 0.9f).toInt()) > 40)
    }

    @Test
    fun aVeryLongNameFillsTheBoxAndIsCutShort() {
        val longest = "Name ".repeat(200)
        for (rtl in listOf(false, true)) {
            val b = AchievementToast.compose("Achievement unlocked", longest, 100, icon, rtl)
            assertEquals(h, b.height)
            assertEquals((h * AchievementToast.MOST_HEIGHTS).toInt() and 1.inv(), b.width)
        }
        // One word with no place to break, and the same in Arabic.
        for (word in listOf("W".repeat(500), "ا".repeat(500), "漢字".repeat(300))) {
            val b = AchievementToast.compose("Achievement unlocked", word, 5, icon, rtl = word.startsWith("ا"))
            assertEquals(h, b.height)
            assertTrue(b.width <= (h * AchievementToast.MOST_HEIGHTS).toInt())
        }
    }

    @Test
    fun aVeryLongHeaderStillLeavesRoomForTheScore() {
        val b = AchievementToast.compose("Achievement unlocked ".repeat(40), "Short", 999_999, icon, rtl = false)
        assertEquals(h, b.height)
        assertEquals((h * AchievementToast.MOST_HEIGHTS).toInt() and 1.inv(), b.width)
    }

    @Test
    fun shortTextsAndNoIconAreStillABox() {
        val bare = AchievementToast.compose("", "", 0, null, rtl = false)
        inBounds(bare)
        assertEquals((h * AchievementToast.LEAST_HEIGHTS).toInt() and 1.inv(), bare.width)
        inBounds(AchievementToast.compose("A", "B", 1, null, rtl = true))
        // Line ends, tabs and strange characters in a name are one line's worth of text.
        inBounds(AchievementToast.compose("Achievement\nunlocked", "Two\nlines\r\nand\ttabs \uD83D\uDE00 \u200F\u202E", 10, icon, rtl = false))
    }

    @Test
    fun theTextsOfEveryLanguageTheAppHasFit() {
        val headers = listOf(
            "Achievement unlocked", "Erfolg freigeschaltet", "Logro desbloqueado", "Succès débloqué", "Pencapaian terbuka",
            "Obiettivo sbloccato", "実績が解除されました", "도전 과제 잠금 해제", "Osiągnięcie odblokowane", "Conquista desbloqueada",
            "Достижение разблокировано", "Başarım kilidi açıldı", "成就已解锁", "تم فتح الإنجاز",
        )
        for (header in headers) {
            val b = AchievementToast.compose(header, "Hat Trick", 25, icon, rtl = header.startsWith("تم"))
            inBounds(b)
            assertTrue(header, whites(b, 0, b.width, 0, h) >= 0)
        }
    }

    @Test
    fun pixelsAreTheIntsTheRuntimeTakesStraightAlpha() {
        val b = AchievementToast.compose("Achievement unlocked", "Hat Trick", 25, icon, rtl = false)
        val ints = AchievementToast.pixels(b)
        assertEquals(b.width * b.height, ints.size)
        val rim = ints[(h / 2) * b.width + b.width / 2]
        assertEquals(b.getPixel(b.width / 2, h / 2), rim)
        // The corner is clear; the middle is the box's own alpha, not premultiplied into the colours.
        assertEquals(0, ints[0] ushr 24)
        assertTrue((ints[2 * b.width + b.width / 2] ushr 24) > 100)
    }

    @Test
    fun theChimeIsASoftShortSoundThatBeginsAndEndsInSilence() {
        val samples = AchievementChime.samples()
        assertTrue(samples.size in (AchievementChime.RATE / 2)..(AchievementChime.RATE * 2))
        val loudest = samples.maxOf { abs(it.toInt()) }
        assertTrue("silent", loudest > 4000)
        assertTrue("loud: $loudest", loudest <= (0.4 * Short.MAX_VALUE).toInt())
        assertEquals(0, samples.first().toInt())
        assertTrue(abs(samples.last().toInt()) <= 2)
        assertNotEquals(0, samples[samples.size / 4].toInt())
        // The same every time, and at any rate a whole sound.
        assertTrue(samples.contentEquals(AchievementChime.samples()))
        assertTrue(AchievementChime.samples(22_050).size in (11_025)..(44_100))
    }

    // ---- the popup of an achievement the game keeps, in the app's language ----------------------------

    private fun gameFolder(): File {
        val dir = java.nio.file.Files.createTempDirectory("achievements").toFile()
        File(dir, "1.png").outputStream().use { icon.compress(Bitmap.CompressFormat.PNG, 100, it) }
        File(dir, "names.toml").writeText(
            """
            title_id = "415608CB"

            [[achievements]]
            id = 1
            gamerscore = 20
            flags = 8
            icon = "1.png"
            label_english = "First Blood"
            description_english = "d"
            locked_english = "l"
            label_spanish = "Primera sangre"
            description_spanish = "d"
            locked_spanish = "l"
            """.trimIndent(),
        )
        return dir
    }

    @Test
    fun theGamesOwnPictureAndTheAppsLanguageMakeThePopup() {
        val dir = gameFolder()
        try {
            val context = RuntimeEnvironment.getApplication()
            val b = AchievementToast.forAchievement(context, dir, 0x415608CBL, 1, "From the runtime", 20)
            inBounds(b)
            val pad = h * 0.14f
            val side = h - 2 * pad
            assertTrue(red(b.getPixel((pad + side / 2).toInt(), h / 2)))
            // An achievement the files do not know is drawn with the runtime's name and no picture.
            val unknown = AchievementToast.forAchievement(context, dir, 0x415608CBL, 99, "From the runtime", 20)
            inBounds(unknown)
            assertTrue(!red(unknown.getPixel((pad + side / 2).toInt(), h / 2)))
            // And so is one in a folder with nothing in it.
            inBounds(AchievementToast.forAchievement(context, File(dir, "none"), 1, 1, "Name", 0))
        } finally {
            dir.deleteRecursively()
        }
    }

    @Test
    @Config(qualifiers = "ar")
    fun inArabicTheBoxIsTurnedOverAndTheHeaderIsArabic() {
        val dir = gameFolder()
        try {
            val context = RuntimeEnvironment.getApplication()
            assertEquals("تم فتح الإنجاز", context.getString(R.string.achievement_unlocked))
            val b = AchievementToast.forAchievement(context, dir, 0x415608CBL, 1, "x", 20)
            inBounds(b)
            val pad = h * 0.14f
            val side = h - 2 * pad
            assertTrue(red(b.getPixel((b.width - pad - side / 2).toInt(), h / 2)))
        } finally {
            dir.deleteRecursively()
        }
    }
}
