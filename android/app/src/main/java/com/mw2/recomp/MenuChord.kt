package com.mw2.recomp

/**
 * ◀◀ (Back, Select) and ▶ (Start) pressed together on the on-screen pad: the
 * way to the game's menu once its Menu button is hidden (MenuButtonSetting).
 * It mirrors Select and Start together on a controller (GameActivity.opensMenu).
 *
 * The two are the game's own buttons too -- ▶ pauses, ◀◀ shows the scoreboard
 * or the objectives -- so a chord must not reach it as two presses. The first
 * of the pair is therefore held back for [windowMillis]: if the other comes
 * down within it, the two are a chord and neither is ever sent; if not, the
 * first is sent when the window is up. A button let go before the window ends
 * is a tap, and is sent at once from then, for [MIN_PRESS_MILLIS], so the
 * game, which reads the pad once a frame, sees it pressed. Either way a lone
 * press reaches the game at most [windowMillis] after the finger came down.
 *
 * A chord needs both fingers down together: the first let go before the
 * second comes down is a tap, and the second a press of its own.
 *
 * Pure arithmetic over times the caller gives: the view asks [holds] each time
 * it pushes a pad state, and [nextChangeAt] when to push another.
 */
class MenuChord(val windowMillis: Long = WINDOW_MILLIS) {

    private class Key {
        var down = false
        var chord = false                 // down as one of a chord: never sent, until it is let go
        var downAt = 0L
        var sendFrom = NOT_YET            // from when the game sees it pressed
        var releasedAt = NOT_YET

        fun reset() {
            down = false
            chord = false
            sendFrom = NOT_YET
            releasedAt = NOT_YET
        }

        /** Whether the game sees this one pressed at [now]. */
        fun sent(now: Long): Boolean {
            if (chord || sendFrom == NOT_YET || now < sendFrom) return false
            return releasedAt == NOT_YET || now < maxOf(releasedAt, sendFrom + MIN_PRESS_MILLIS)
        }

        /** The next time after [now] at which [sent] changes, or [NOT_YET]. */
        fun nextChangeAt(now: Long): Long {
            if (chord || sendFrom == NOT_YET) return NOT_YET
            if (now < sendFrom) return sendFrom
            if (releasedAt == NOT_YET) return NOT_YET
            val end = maxOf(releasedAt, sendFrom + MIN_PRESS_MILLIS)
            return if (now < end) end else NOT_YET
        }
    }

    private val keys = arrayOf(Key(), Key())

    /**
     * [button] ([BACK] or [START]) came down at [now]. Returns true when this
     * press completes a chord: the menu is to open, and neither button is
     * sent to the game.
     */
    fun press(button: Int, now: Long): Boolean {
        val key = keys[button]
        val other = keys[1 - button]
        key.reset()
        key.down = true
        key.downAt = now
        key.sendFrom = now + windowMillis
        if (other.down && !other.chord && now < other.sendFrom) {
            other.chord = true
            key.chord = true
            return true
        }
        return false
    }

    /** [button] came up at [now]. */
    fun release(button: Int, now: Long) {
        val key = keys[button]
        if (!key.down) return
        key.down = false
        if (key.chord) {
            // Never sent, and not sent now: the other of the pair may still be down.
            key.chord = false
            key.sendFrom = NOT_YET
            return
        }
        key.releasedAt = now
        // A tap: sent from now on, not held back for the rest of the window.
        if (now < key.sendFrom) key.sendFrom = now
    }

    /** Everything up, at once: the pad is hidden, edited, paused, or the menu is open. */
    fun cancel() {
        keys.forEach { it.reset() }
    }

    /** The game sees [button] pressed at [now]. */
    fun holds(button: Int, now: Long): Boolean = keys[button].sent(now)

    /** Whether [button] is down as one of a chord at the moment. */
    fun inChord(button: Int): Boolean = keys[button].chord

    /** The next time after [now] at which either button changes for the game, or [NOT_YET] when none will on its own. */
    fun nextChangeAt(now: Long): Long = minOf(keys[BACK].nextChangeAt(now), keys[START].nextChangeAt(now))

    companion object {
        const val BACK = 0
        const val START = 1

        /** About a quarter of a second: two thumbs meant as one gesture land inside it, one thumb on one button is not made to wait longer. */
        const val WINDOW_MILLIS = 250L

        /** Two frames of the slower titles: enough for the game's own poll to see the button. */
        const val MIN_PRESS_MILLIS = 70L

        const val NOT_YET = Long.MAX_VALUE

        /** The button an on-screen element is, or -1 when it is neither (ControlLayout's ids). */
        fun buttonOf(id: String): Int = when (id.lowercase()) {
            "back" -> BACK
            "start" -> START
            else -> -1
        }
    }
}
