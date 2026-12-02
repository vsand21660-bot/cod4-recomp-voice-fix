package com.mw2.recomp

/**
 * "Menu button: shown / hidden": whether the Menu button at the top right of
 * the game is on screen. Hiding it is for a player on the on-screen pad who
 * wants the whole picture; the menu is then opened by ◀◀ and ▶ together on the
 * screen ([MenuChord]), by Select and Start together on a controller, or by
 * Android's Back.
 *
 * The first time it is hidden the player is told how to get the menu back;
 * after that, never again ([hide] says whether to tell). Kept apart from
 * Prefs' file so it is checked without a phone: [Flags] is what Prefs gives it.
 */
class MenuButtonSetting(private val flags: Flags) {

    /** Where the two booleans live: Prefs' file, or a map in a test. */
    interface Flags {
        fun get(key: String, default: Boolean): Boolean
        fun set(key: String, value: Boolean)
    }

    /** Shown unless the player hid it. */
    val shown: Boolean get() = flags.get(KEY_SHOWN, true)

    /** The Menu button is back. */
    fun show() = flags.set(KEY_SHOWN, true)

    /**
     * The Menu button is hidden. Returns true exactly once, the first time:
     * the player is to be told now how to open the menu.
     */
    fun hide(): Boolean {
        flags.set(KEY_SHOWN, false)
        if (flags.get(KEY_NOTICE_SEEN, false)) return false
        flags.set(KEY_NOTICE_SEEN, true)
        return true
    }

    companion object {
        const val KEY_SHOWN = "menuButtonShown"
        const val KEY_NOTICE_SEEN = "seenMenuHiddenNotice"
    }
}
