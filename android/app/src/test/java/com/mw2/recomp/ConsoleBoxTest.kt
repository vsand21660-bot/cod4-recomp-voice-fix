package com.mw2.recomp

import com.mw2.recomp.ConsoleBox.Chip
import com.mw2.recomp.ConsoleBox.Game
import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * The Console box's entries per title (ConsoleBox.kt): which each title's
 * executable has a command or a dvar for. The table is in docs/android.md,
 * "The Console box"; a change here is a change of what a title was seen to
 * have.
 */
class ConsoleBoxTest {
    private val cheats = setOf(Chip.GOD, Chip.ALL_WEAPONS, Chip.FLY)

    private fun chips(game: Game, multiplayer: Boolean = false) = ConsoleBox.chips(game, multiplayer)

    @Test
    fun theViewAndTheCounterAreOfferedInEveryTitle() {
        for (game in Game.entries) for (multiplayer in listOf(false, true)) {
            val offered = chips(game, multiplayer)
            assertTrue("$game $multiplayer", offered.containsAll(listOf(Chip.FOV_WIDE, Chip.FOV_DEFAULT, Chip.SHOW_FPS, Chip.HIDE_GUN)))
        }
    }

    @Test
    fun blackOpsThreeAndAdvancedWarfareAndGhostsHaveNoCheatEntries() {
        // The reports of C0301 and seven more: God mode and All weapons that do nothing.
        for (game in listOf(Game.BO3, Game.AW, Game.GHOSTS)) for (multiplayer in listOf(false, true)) {
            val offered = chips(game, multiplayer)
            assertTrue("$game $multiplayer", offered.none { it in cheats })
            assertEquals("$game $multiplayer", R.string.console_hint_no_cheats, ConsoleBox.hint(game, multiplayer))
        }
    }

    @Test
    fun modernWarfareThreeHasNoCheatCommandsEither() {
        for (multiplayer in listOf(false, true)) {
            assertTrue(chips(Game.MW3, multiplayer).none { it in cheats })
            assertEquals(R.string.console_hint_no_cheats, ConsoleBox.hint(Game.MW3, multiplayer))
        }
    }

    @Test
    fun modernWarfareTwoHasThemInTheCampaignAndNotInTheMultiplayer() {
        assertTrue(chips(Game.MW2, false).containsAll(cheats))
        assertEquals(R.string.console_hint, ConsoleBox.hint(Game.MW2, false))
        assertTrue(chips(Game.MW2, true).none { it in cheats })
        assertEquals(R.string.console_hint_no_cheats, ConsoleBox.hint(Game.MW2, true))
    }

    @Test
    fun theOlderEnginesAndBlackOpsHaveThemInBothExecutables() {
        for (game in listOf(Game.COD4, Game.WAW, Game.BO1)) for (multiplayer in listOf(false, true)) {
            assertEquals("$game $multiplayer", Chip.entries.toList(), chips(game, multiplayer))
            assertEquals(R.string.console_hint, ConsoleBox.hint(game, multiplayer))
        }
    }

    @Test
    fun fullBrightIsLeftOutWhereTheExecutableHasNoSuchDvar() {
        assertFalse(Chip.FULL_BRIGHT in chips(Game.AW))
        assertFalse(Chip.FULL_BRIGHT in chips(Game.GHOSTS, true))
        // Black Ops III's dvar names are hashed: nothing was read there, so the entry stays as it was.
        assertTrue(Chip.FULL_BRIGHT in chips(Game.BO3))
        for (game in listOf(Game.MW2, Game.MW3, Game.COD4, Game.WAW, Game.BO1)) assertTrue("$game", Chip.FULL_BRIGHT in chips(game))
    }

    @Test
    fun theEntriesThatStayKeepTheirOrderAndTheirCommands() {
        assertEquals(
            listOf("cg_fov 85", "cg_fov 65", "cg_drawFPS 1", "r_fullbright 1", "cg_drawGun 0"),
            chips(Game.BO3).map { it.command },
        )
        assertEquals(
            listOf("cg_fov 85", "cg_fov 65", "cg_drawFPS 1", "god", "give all", "ufo", "r_fullbright 1", "cg_drawGun 0"),
            chips(Game.COD4).map { it.command },
        )
    }

    @Test
    fun theLineWithoutCheatsNamesNoneInAnyLanguage() {
        // The example line of a title with no cheat entries must not suggest the commands it left out, in the 13 languages.
        val res = File("src/main/res")
        val folders = res.listFiles { f -> f.isDirectory && f.name.startsWith("values") }.orEmpty()
        val line = Regex("""<string name="console_hint_no_cheats">([^<]*)</string>""")
        var seen = 0
        for (folder in folders) {
            val text = File(folder, "strings.xml").takeIf { it.isFile }?.readText() ?: continue
            val found = line.find(text)
            assertTrue("${folder.name} has no console_hint_no_cheats", found != null)
            val hint = found!!.groupValues[1]
            assertFalse("${folder.name}: $hint", hint.contains("god") || hint.contains("give"))
            assertTrue("${folder.name}: $hint", hint.contains("cg_fov 85") && hint.contains("cg_drawFPS 1"))
            seen++
        }
        assertEquals(14, seen)
    }
}
