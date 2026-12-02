package com.mw2.recomp

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File
import java.util.Locale
import java.util.TimeZone

/**
 * What the app reads of the runtime's achievement files (Achievements.kt):
 * the TOML subset they are written in, both forms of the unlock file
 * PortZone reads, the order of the list, and what a secret achievement says.
 */
class AchievementsTest {
    private val folder = File("achievements")

    /** A Windows FILETIME for a Unix time in milliseconds. */
    private fun filetime(unixMillis: Long): Long = (unixMillis + 11_644_473_600_000L) * 10_000L

    // 2 Dec 2026 12:00:00 UTC, and an hour either side of it.
    private val noon = 1_796_212_800_000L
    private val earlier = noon - 3_600_000L
    private val later = noon + 3_600_000L

    /**
     * Four achievements as the runtime's names.toml writes them
     * (runtime/achievement_store.cpp FormatNames): 1 and 3 are listed before
     * they are earned (flags 8), 2 and 4 are secret (flags 0), and 4 has no
     * Spanish; "english" is every one's fallback.
     */
    private val names = """
        # The game's achievements.

        title_id = "415608CB"

        [[achievements]]
        id = 1
        gamerscore = 10
        flags = 8
        icon = "1.png"
        label_english = "First"
        description_english = "Did the first thing."
        locked_english = "Do the first thing."
        label_spanish = "Primero"
        description_spanish = "Hizo lo primero."
        locked_spanish = "Haz lo primero."

        [[achievements]]
        id = 2
        gamerscore = 25
        flags = 0
        icon = "2.png"
        label_english = "Hidden \"Gem\""
        description_english = "Found the gem."
        locked_english = "Secret achievement"
        label_spanish = "Gema \u00F3culta"
        description_spanish = "Encontr\u00F3 la gema."
        locked_spanish = "Logro secreto"

        [[achievements]]
        id = 3
        gamerscore = 50
        flags = 8
        icon = "3.png"
        label_english = "Third"
        description_english = "Did the third thing."
        locked_english = "Do the third thing."

        [[achievements]]
        id = 4
        gamerscore = 5
        flags = 0
        label_english = "Fourth"
        description_english = "Did the fourth thing."
        locked_english = ""
    """.trimIndent()

    private fun unlocks(text: String): (String) -> String? = { title -> if (title == "415608CB") text else null }

    private fun listing(unlockText: String?, language: String = "english"): Achievements.Listing {
        val unlockFile: (String) -> String? = if (unlockText == null) { _ -> null } else unlocks(unlockText)
        return Achievements.build(folder, 0x415608CBL, language, names, unlockFile)!!
    }

    // ---- the unlock file, both forms ------------------------------------------------------

    @Test
    fun theTableFormGivesEachIdItsFiletime() {
        val earned = Achievements.earned(
            """
            # written as each is earned
            [unlocked.4]
            filetime = ${filetime(earlier)}

            [unlocked.1]
            filetime = ${filetime(later)}
            """.trimIndent(),
        )
        assertEquals(setOf(1, 4), earned.keys)
        assertEquals(later, Achievements.millisOf(earned.getValue(1)))
        assertEquals(earlier, Achievements.millisOf(earned.getValue(4)))
    }

    @Test
    fun theOlderArrayFormGivesIdsWithNoTime() {
        val earned = Achievements.earned("unlocked = [\n  3,\n  1, # a comment\n  7,\n]\n")
        assertEquals(setOf(1, 3, 7), earned.keys)
        assertTrue(earned.values.all { it == 0L })
        assertEquals(emptyMap<Int, Long>(), Achievements.earned("unlocked = []"))
    }

    @Test
    fun aTableWithoutAFiletimeIsEarnedAtAnUnknownTime() {
        assertEquals(mapOf(9 to 0L), Achievements.earned("[unlocked.9]\n"))
        assertEquals(mapOf(9 to 0L), Achievements.earned("[unlocked.\"9\"]\nother = true\n"))
    }

    @Test
    fun anUnlockFileNotWholeOrNotOneIsNobodysAchievements() {
        assertEquals(emptyMap<Int, Long>(), Achievements.earned(""))
        // A number with no line end after it is whole; one with nothing after the = is not.
        assertEquals(mapOf(1 to 12L), Achievements.earned("[unlocked.1]\nfiletime = 12"))
        assertEquals(emptyMap<Int, Long>(), Achievements.earned("[unlocked.1]\nfiletime ="))
        assertEquals(emptyMap<Int, Long>(), Achievements.earned("[unlocked.1]\nfiletime = \"cut"))
        assertEquals(emptyMap<Int, Long>(), Achievements.earned("\u0000\u0001 not toml at all"))
        // Ids that are not positive numbers are not ids.
        assertEquals(setOf(5), Achievements.earned("[unlocked.0]\n[unlocked.abc]\n[unlocked.-3]\n[unlocked.5]\n").keys)
    }

    @Test
    fun filetimeBecomesUnixMilliseconds() {
        assertEquals(0L, Achievements.millisOf(0))
        assertEquals(0L, Achievements.millisOf(-5))
        assertEquals(0L, Achievements.millisOf(filetime(0)))
        assertEquals(noon, Achievements.millisOf(filetime(noon)))
    }

    // ---- the list ---------------------------------------------------------------------------

    @Test
    fun earnedComeFirstTheNewestFirstThenTheRestInTheGamesOrder() {
        val unlockText = "[unlocked.4]\nfiletime = ${filetime(earlier)}\n[unlocked.3]\nfiletime = ${filetime(later)}\n"
        val shown = listing(unlockText).achievements
        // 3 (later), 4 (earlier), then 1 and 2 as the game lists them.
        assertEquals(listOf(3, 4, 1, 2), shown.map { it.id })
        assertEquals(listOf(true, true, false, false), shown.map { it.earned })
    }

    @Test
    fun anEarnedOneWithNoTimeFollowsThoseWithOne() {
        val shown = listing("[unlocked.1]\n[unlocked.2]\nfiletime = ${filetime(earlier)}\n").achievements
        assertEquals(listOf(2, 1, 3, 4), shown.map { it.id })
        assertNull(shown.first { it.id == 3 }.earnedAt)
        assertEquals(0L, shown.first { it.id == 1 }.earnedAt)
    }

    @Test
    fun theOlderFormListsEarnedFirstInTheGamesOrder() {
        assertEquals(listOf(1, 3, 2, 4), listing("unlocked = [3, 1]").achievements.map { it.id })
    }

    @Test
    fun nothingEarnedKeepsTheGamesOrder() {
        val none = listing(null)
        assertEquals(listOf(1, 2, 3, 4), none.achievements.map { it.id })
        assertEquals(0, none.earned)
        assertEquals(0, none.gamerscore)
        assertEquals(90, none.totalGamerscore)
    }

    @Test
    fun theHeaderCountsAchievementsAndGamerscore() {
        val got = listing("[unlocked.1]\nfiletime = ${filetime(noon)}\n[unlocked.3]\nfiletime = ${filetime(later)}\n")
        assertEquals(2, got.earned)
        assertEquals(4, got.achievements.size)
        assertEquals(60, got.gamerscore)
        assertEquals(90, got.totalGamerscore)
    }

    @Test
    fun anIdTheGameDoesNotListIsNotCounted() {
        assertEquals(1, listing("[unlocked.1]\n[unlocked.99]\n").earned)
    }

    // ---- secret ones ----------------------------------------------------------------------------

    @Test
    fun anAchievementWithoutTheShowUnachievedFlagIsSecret() {
        val all = listing(null).achievements.associateBy { it.id }
        assertEquals(listOf(false, true, false, true), (1..4).map { all.getValue(it).secret })
    }

    @Test
    fun aSecretOneSaysNothingOfItselfUntilItIsEarned() {
        val secret = listing(null).achievements.first { it.id == 2 }
        val said = Achievements.present(secret, "Secret achievement", "Keep playing")
        assertEquals("Secret achievement", said.name)
        assertEquals("Keep playing", said.description)
        assertFalse(said.iconShown)
        assertTrue(said.dimmed)
        assertFalse(said.name.contains("Gem"))
        assertFalse(said.description.contains("gem"))

        val earned = listing("[unlocked.2]\nfiletime = ${filetime(noon)}\n").achievements.first { it.id == 2 }
        val told = Achievements.present(earned, "Secret achievement", "Keep playing")
        assertEquals("Hidden \"Gem\"", told.name)
        assertEquals("Found the gem.", told.description)
        assertTrue(told.iconShown)
        assertFalse(told.dimmed)
    }

    @Test
    fun aLockedOneInTheListSaysWhatItAsksAndIsDimmed() {
        val third = listing(null).achievements.first { it.id == 3 }
        val said = Achievements.present(third, "Secret achievement", "Keep playing")
        assertEquals("Third", said.name)
        assertEquals("Do the third thing.", said.description)
        assertTrue(said.iconShown)
        assertTrue(said.dimmed)
    }

    @Test
    fun aLockedOneWithNoLockedTextSaysItsDescription() {
        val fourth = listing(null).achievements.first { it.id == 4 }
        assertEquals("Did the fourth thing.", Achievements.present(fourth.copy(secret = false), "S", "H").description)
    }

    @Test
    fun anEarnedOneIsNotDimmedAndSaysWhatItWas() {
        val first = listing("[unlocked.1]\nfiletime = ${filetime(noon)}\n").achievements.first { it.id == 1 }
        val said = Achievements.present(first, "S", "H")
        assertEquals("First", said.name)
        assertEquals("Did the first thing.", said.description)
        assertFalse(said.dimmed)
    }

    @Test
    fun aFlagsFieldThatIsMissingMeansNotSecret() {
        val text = "title_id = \"1\"\n[[achievements]]\nid = 7\nlabel_english = \"Seven\"\n"
        val seven = Achievements.build(folder, 1, "english", text) { null }!!.achievements.single()
        assertFalse(seven.secret)
    }

    // ---- languages ---------------------------------------------------------------------------------

    @Test
    fun textsComeInThePlayersLanguageWhereTheGameHasIt() {
        val spanish = listing(null, "spanish").achievements.associateBy { it.id }
        assertEquals("Primero", spanish.getValue(1).name)
        assertEquals("Hizo lo primero.", spanish.getValue(1).description)
        assertEquals("Haz lo primero.", spanish.getValue(1).locked)
        assertEquals("Gema óculta", spanish.getValue(2).name)
        assertEquals("Logro secreto", spanish.getValue(2).locked)
    }

    @Test
    fun anAchievementWithoutTheLanguageFallsBackToEnglish() {
        val spanish = listing(null, "spanish").achievements.associateBy { it.id }
        assertEquals("Third", spanish.getValue(3).name)
        assertEquals("Do the third thing.", spanish.getValue(3).locked)
        // And a language the game has none of at all.
        assertEquals("First", listing(null, "korean").achievements.first { it.id == 1 }.name)
    }

    @Test
    fun anEntryWithNoEnglishTakesAnyLanguageItHas() {
        val text = "title_id = \"1\"\n[[achievements]]\nid = 1\nlabel_german = \"Eins\"\n"
        assertEquals("Eins", Achievements.build(folder, 1, "english", text) { null }!!.achievements.single().name)
    }

    @Test
    fun theAppsLanguageIsTheConsolesOrEnglish() {
        val expected = mapOf(
            "en" to "english", "ja" to "japanese", "de" to "german", "fr" to "french", "es" to "spanish",
            "it" to "italian", "ko" to "korean", "pt" to "portuguese", "pl" to "polish", "ru" to "russian",
            "zh" to "schinese",
            // The console had none of these.
            "ar" to "english", "in" to "english", "tr" to "english",
        )
        for ((tag, language) in expected) assertEquals(tag, language, Achievements.language(Locale.forLanguageTag(tag)))
        assertEquals("tchinese", Achievements.language(Locale.forLanguageTag("zh-TW")))
        assertEquals("tchinese", Achievements.language(Locale.forLanguageTag("zh-Hant")))
        assertEquals("schinese", Achievements.language(Locale.forLanguageTag("zh-CN")))
    }

    // ---- what is not a names.toml -------------------------------------------------------------------------

    @Test
    fun noNamesFileOrACutOneIsNoListing() {
        assertNull(Achievements.read(File("no-such-folder-here"), 1, "english"))
        assertNull(Achievements.build(folder, 1, "english", names.substring(0, names.length - 3)) { null })
        assertTrue(Achievements.build(folder, 1, "english", "") { null }!!.achievements.isEmpty())
    }

    @Test
    fun aGameWhoseDiscListsNoneIsAnEmptyListing() {
        val empty = Achievements.build(folder, 1, "english", "title_id = \"415608CB\"\nachievements = []\n") { null }
        assertNotNull(empty)
        assertTrue(empty!!.achievements.isEmpty())
        assertEquals(0, empty.totalGamerscore)
    }

    @Test
    fun anIconNamedAPathIsNoIcon() {
        val text = "title_id = \"1\"\n[[achievements]]\nid = 1\nicon = \"../../x.png\"\n[[achievements]]\nid = 2\nicon = \"2.png\"\n"
        val shown = Achievements.build(File("a"), 1, "english", text) { null }!!.achievements
        assertNull(shown.first { it.id == 1 }.icon)
        assertEquals(File(File("a"), "2.png"), shown.first { it.id == 2 }.icon)
    }

    @Test
    fun theTitleIdOfTheUnlockFileIsTheOneNamesTomlSays() {
        var asked = ""
        Achievements.build(folder, 0x415608CBL, "english", "title_id = \"41560817\"\nachievements = []\n") { asked = it; null }
        assertEquals("41560817", asked)
        // None given: the app's own title; one that is not a name of a file is not used.
        Achievements.build(folder, 0x415608CBL, "english", "achievements = []\n") { asked = it; null }
        assertEquals("415608CB", asked)
        Achievements.build(folder, 0x415608CBL, "english", "title_id = \"../../x\"\nachievements = []\n") { asked = it; null }
        assertEquals("415608CB", asked)
    }

    @Test
    fun readsTheFilesOfAFolder() {
        val dir = java.nio.file.Files.createTempDirectory("achievements").toFile()
        try {
            File(dir, "names.toml").writeText(names)
            File(dir, "415608CB.toml").writeText("[unlocked.3]\nfiletime = ${filetime(noon)}\n")
            val got = Achievements.read(dir, 0, "english")!!
            assertEquals(listOf(3, 1, 2, 4), got.achievements.map { it.id })
            assertEquals(File(dir, "3.png"), got.achievements.first().icon)
            assertEquals("Hidden \"Gem\"", Achievements.find(dir, 0, "english", 2)!!.name)
            assertNull(Achievements.find(dir, 0, "english", 77))
        } finally {
            dir.deleteRecursively()
        }
    }

    @Test
    fun theDateIsInThePlayersFormatAndEmptyWhenNotKnown() {
        val before = TimeZone.getDefault()
        TimeZone.setDefault(TimeZone.getTimeZone("UTC"))
        try {
            assertEquals("", Achievements.dateText(0, Locale.US))
            val us = Achievements.dateText(noon, Locale.US)
            assertTrue(us, us.contains("2026") && us.contains("Dec"))
            assertTrue(Achievements.dateText(noon, Locale.GERMANY).contains("2026"))
        } finally {
            TimeZone.setDefault(before)
        }
    }

    // ---- the TOML reader itself ---------------------------------------------------------------------------------

    @Test
    fun tomlReadsTheValuesTheFilesUse() {
        val document = Toml.parse(
            """
            top = "a \"quoted\" \\ \t tab \u00E9 \U0001F600"
            literal = 'C:\no\escapes'
            count = 1_000
            negative = -7
            ratio = 1.5
            yes = true
            no = false
            list = [1, 2,
                3]
            nested = { a = 1, b.c = "x" }
            [table.inner]
            key = 1 # trailing comment
            [[rows]]
            n = 1
            [[rows]]
            n = 2
            "quoted key" = 3
            """.trimIndent(),
        )
        assertEquals("a \"quoted\" \\ \t tab é \uD83D\uDE00", document["top"])
        assertEquals("C:\\no\\escapes", document["literal"])
        assertEquals(1000L, document["count"])
        assertEquals(-7L, document["negative"])
        assertEquals(1.5, document["ratio"])
        assertEquals(true, document["yes"])
        assertEquals(false, document["no"])
        assertEquals(listOf(1L, 2L, 3L), document["list"])
        assertEquals(mapOf("a" to 1L, "b" to mapOf("c" to "x")), document["nested"])
        assertEquals(mapOf("inner" to mapOf("key" to 1L)), document["table"])
        val rows = document["rows"] as List<*>
        assertEquals(2, rows.size)
        assertEquals(3L, (rows[1] as Map<*, *>)["quoted key"])
    }

    @Test
    fun tomlRefusesWhatIsNotWholeInsteadOfGuessing() {
        val bad = listOf(
            "a = ", "a = \"open", "a = [1, 2", "a = { b = 1", "[table", "[[rows]", "a = 1 b = 2", "a = nope",
            "a = 1\na = 2", "a = \"\\q\"", "a = \"\\u12\"", "= 1", "a = 1\n[a]\n",
        )
        for (text in bad) {
            try {
                Toml.parse(text)
                throw AssertionError("parsed: $text")
            } catch (_: Toml.Error) {
            }
        }
    }

    @Test
    fun tomlHandlesWindowsLineEndsAndAnEmptyDocument() {
        assertEquals(emptyMap<String, Any?>(), Toml.parse(""))
        assertEquals(emptyMap<String, Any?>(), Toml.parse("\n# only a comment\r\n"))
        assertEquals(mapOf("a" to 1L, "b" to "x"), Toml.parse("a = 1\r\nb = \"x\"\r\n"))
    }

    @Test
    fun aLongNamesFileIsReadAtOnce() {
        val text = buildString {
            append("title_id = \"415608CB\"\n")
            for (i in 1..200) {
                append("\n[[achievements]]\nid = $i\ngamerscore = 5\nflags = 8\nicon = \"$i.png\"\n")
                for (language in listOf("english", "japanese", "schinese", "russian")) {
                    append("label_$language = \"Label $i\"\ndescription_$language = \"What $i asks of you\"\nlocked_$language = \"\"\n")
                }
            }
        }
        val got = Achievements.build(folder, 1, "russian", text) { null }!!
        assertEquals(200, got.achievements.size)
        assertEquals(1000, got.totalGamerscore)
        assertEquals((1..200).toList(), got.achievements.map { it.id })
    }
}
