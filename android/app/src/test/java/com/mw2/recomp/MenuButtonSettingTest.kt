package com.mw2.recomp

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

/**
 * "Menu button: shown / hidden": shown until hidden, the choice kept in the
 * file Prefs keeps (here a map standing for it, as a second Prefs over the same
 * file sees it), the notice about the way to the menu given once, and the
 * texts in the app and in every language.
 */
class MenuButtonSettingTest {

    private class MapFlags(val map: MutableMap<String, Boolean> = HashMap()) : MenuButtonSetting.Flags {
        override fun get(key: String, default: Boolean) = map[key] ?: default
        override fun set(key: String, value: Boolean) { map[key] = value }
    }

    @Test
    fun theButtonIsShownUntilThePlayerHidesIt() {
        assertTrue(MenuButtonSetting(MapFlags()).shown)
    }

    @Test
    fun theChoiceIsKeptForTheNextRun() {
        val file = MapFlags()
        MenuButtonSetting(file).hide()
        assertFalse(MenuButtonSetting(file).shown)         // the next run's own object, same file
        MenuButtonSetting(file).show()
        assertTrue(MenuButtonSetting(file).shown)
    }

    @Test
    fun theNoticeIsGivenTheFirstTimeItIsHiddenAndNeverAgain() {
        val file = MapFlags()
        val setting = MenuButtonSetting(file)
        assertTrue(setting.hide())
        assertFalse(setting.hide())
        setting.show()
        assertFalse(setting.hide())                        // hidden again after it was shown: not told again
        assertFalse(MenuButtonSetting(file).hide())        // nor by another run
        assertFalse(setting.shown)
    }

    @Test
    fun showingItNeverCountsAsTheNotice() {
        val file = MapFlags()
        val setting = MenuButtonSetting(file)
        setting.show()
        assertTrue(setting.hide())
    }

    @Test
    fun prefsKeepsItInItsOwnFileUnderTheseKeys() {
        val prefs = File("src/main/java/com/mw2/recomp/Prefs.kt").readText()
        assertTrue(prefs.contains("MenuButtonSetting(object : MenuButtonSetting.Flags"))
        assertTrue(prefs.contains("store.getBoolean(key, default)"))
        assertTrue(prefs.contains("store.edit().putBoolean(key, value).apply()"))
        assertEquals("menuButtonShown", MenuButtonSetting.KEY_SHOWN)
        assertEquals("seenMenuHiddenNotice", MenuButtonSetting.KEY_NOTICE_SEEN)
    }

    @Test
    fun theTextsAreInTheAppAndInEveryLanguage() {
        val names = listOf("menu_button", "menu_button_shown", "menu_button_hidden", "menu_button_hint", "menu_hidden_notice")
        val res = File("src/main/res")
        val dirs = res.listFiles { f -> f.name == "values" || f.name.startsWith("values-") }.orEmpty()
        assertEquals("English and 13 languages", 14, dirs.size)
        for (dir in dirs) {
            val text = File(dir, "strings.xml").readText()
            for (name in names) assertTrue("${dir.name}: $name", text.contains("<string name=\"$name\">"))
        }
        // The notice names both ways in and the third.
        for (dir in dirs) {
            val notice = Regex("""<string name="menu_hidden_notice">(.*)</string>""").find(File(dir, "strings.xml").readText())!!.groupValues[1]
            assertTrue("${dir.name}: ◀◀ and ▶", notice.contains("◀◀") && notice.contains("▶"))
            assertTrue("${dir.name}: Select + Start", notice.contains("Select + Start"))
        }
    }
}
