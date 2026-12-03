package com.mw2.recomp

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

/**
 * What Add DLC says of Compatibility Packs still to add (dlc_packs_missing)
 * is each title's own. The text in `main` is Advanced Warfare's: six packs,
 * in its folder of the console's hard disk. Black Ops III needs two, in
 * another folder, and has its text in its own source set (src/bo3), in every
 * language: a language without it would tell a Black Ops III player to add
 * six packs from Advanced Warfare's folder.
 */
class PacksMissingTextTest {
    private val res = File("src")

    private val languages = listOf("", "-ar", "-de", "-es", "-fr", "-in", "-it", "-ja", "-ko", "-pl", "-pt-rBR", "-ru", "-tr", "-zh-rCN")

    private fun text(set: String, language: String): String? {
        val file = File(res, "$set/res/values$language/strings.xml")
        if (!file.isFile) return null
        return Regex("""<string name="dlc_packs_missing">(.*?)</string>""", RegexOption.DOT_MATCHES_ALL).find(file.readText())?.groupValues?.get(1)
    }

    @Test
    fun blackOps3SaysItsOwnTwoPacksInEveryLanguage() {
        for (language in languages) {
            val said = text("bo3", language)
            assertTrue("bo3 has no dlc_packs_missing in values$language", said != null)
            // Its folder of the console's disk, and not Advanced Warfare's.
            assertTrue("values$language names the wrong folder", said!!.contains("4156091D") && !said.contains("41560914"))
            // Not Advanced Warfare's six, nor its fall back to the disc's multiplayer.
            assertFalse("values$language says six", Regex("""\b(six|sechs|seis|sei|6)\b|六つ|6つ|6개|六个|sześciu|шесть|altı|enam""", RegexOption.IGNORE_CASE).containsMatchIn(said))
        }
    }

    @Test
    fun advancedWarfareKeepsItsSixInItsOwnFolder() {
        for (language in languages) {
            val said = text("main", language)
            assertTrue("main has no dlc_packs_missing in values$language", said != null)
            assertTrue("values$language names the wrong folder", said!!.contains("41560914") && !said.contains("4156091D"))
        }
    }
}
