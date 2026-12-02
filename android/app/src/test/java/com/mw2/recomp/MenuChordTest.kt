package com.mw2.recomp

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * ◀◀ and ▶ together on the on-screen pad open the menu without either
 * reaching the game: the first of the pair is held back for the window, a
 * lone press is sent once it is up (or at once, when it is a tap), and a
 * chord is never sent whichever of the two comes up first.
 */
class MenuChordTest {
    private val window = MenuChord.WINDOW_MILLIS
    private val back = MenuChord.BACK
    private val start = MenuChord.START

    private fun chord() = MenuChord()

    @Test
    fun bothInsideTheWindowAreAChordAndNeitherIsEverSent() {
        val c = chord()
        assertFalse(c.press(back, 1000))
        assertFalse(c.holds(back, 1000))
        assertTrue(c.press(start, 1100))            // 100 ms later: the chord
        assertTrue(c.inChord(back))
        assertTrue(c.inChord(start))
        // Not at the end of the window, nor for as long as the fingers stay down.
        for (t in listOf(1100L, 1250L, 1251L, 1400L, 5000L, 60_000L)) {
            assertFalse("back at $t", c.holds(back, t))
            assertFalse("start at $t", c.holds(start, t))
        }
        assertEquals(MenuChord.NOT_YET, c.nextChangeAt(1100))
    }

    @Test
    fun theOrderIsNoMatter() {
        val c = chord()
        assertFalse(c.press(start, 0))
        assertTrue(c.press(back, 40))
        assertFalse(c.holds(start, 300))
        assertFalse(c.holds(back, 300))
    }

    @Test
    fun theSecondJustInsideTheWindowIsAChordAndJustOutsideIsNot() {
        val inside = chord()
        inside.press(back, 0)
        assertTrue(inside.press(start, window - 1))

        val outside = chord()
        outside.press(back, 0)
        assertFalse(outside.press(start, window))
        // The first has been sent by then: the game saw it, and this is not made a chord afterwards.
        assertTrue(outside.holds(back, window))
        assertFalse(outside.inChord(back))
    }

    @Test
    fun aLoneHoldReachesTheGameWhenTheWindowIsUpAndStaysWhileHeld() {
        val c = chord()
        c.press(start, 1000)
        assertFalse(c.holds(start, 1000))
        assertFalse(c.holds(start, 1000 + window - 1))
        assertEquals(1000 + window, c.nextChangeAt(1000))
        assertTrue(c.holds(start, 1000 + window))
        assertTrue(c.holds(start, 90_000))
        assertEquals(MenuChord.NOT_YET, c.nextChangeAt(1000 + window))
        // Up after the window: it goes up with the finger.
        c.release(start, 5000)
        assertFalse(c.holds(start, 5000))
        assertFalse(c.holds(back, 5000))
    }

    @Test
    fun aLoneBackIsHeldBackJustTheSameAndIsNotMixedUpWithStart() {
        val c = chord()
        c.press(back, 0)
        assertFalse(c.holds(start, window))
        assertTrue(c.holds(back, window))
    }

    @Test
    fun aTapIsSentAtOnceOnReleaseForTwoFramesAndNoLonger() {
        val c = chord()
        c.press(start, 1000)
        c.release(start, 1060)             // a quick tap, well inside the window
        assertFalse(c.holds(start, 1059))
        assertTrue(c.holds(start, 1060))
        assertTrue(c.holds(start, 1060 + MenuChord.MIN_PRESS_MILLIS - 1))
        assertFalse(c.holds(start, 1060 + MenuChord.MIN_PRESS_MILLIS))
        assertEquals(1060 + MenuChord.MIN_PRESS_MILLIS, c.nextChangeAt(1060))
        assertEquals(MenuChord.NOT_YET, c.nextChangeAt(1060 + MenuChord.MIN_PRESS_MILLIS))
    }

    @Test
    fun aLonePressIsNeverLaterThanTheWindow() {
        // Whenever it is let go, the game has seen the press by press time + window + the minimum.
        for (heldFor in listOf(0L, 10L, 100L, 249L, 250L, 251L, 400L)) {
            val c = chord()
            c.press(back, 0)
            c.release(back, heldFor)
            var seenAt = -1L
            for (t in 0L..600L) if (c.holds(back, t)) { seenAt = t; break }
            assertTrue("held for $heldFor: seen at $seenAt", seenAt in 0..window)
        }
    }

    @Test
    fun aChordLetGoOfInEitherOrderSendsNothingOnTheWay() {
        for (first in listOf(back, start)) {
            val second = 1 - first
            val c = chord()
            c.press(back, 0)
            c.press(start, 50)
            // Let go of the first of the two, then the other, 40 ms and then 500 ms on.
            c.release(first, 90)
            assertFalse(c.holds(first, 90))
            assertFalse(c.holds(second, 90))
            assertFalse(c.holds(second, 300))
            c.release(second, 590)
            for (t in listOf(590L, 600L, 700L, 5000L)) {
                assertFalse(c.holds(first, t))
                assertFalse(c.holds(second, t))
            }
            assertEquals(MenuChord.NOT_YET, c.nextChangeAt(590))
        }
    }

    @Test
    fun theNextChordIsAChordToo() {
        val c = chord()
        c.press(back, 0); c.press(start, 10)
        c.release(back, 100); c.release(start, 110)
        assertFalse(c.press(back, 2000))
        assertTrue(c.press(start, 2030))
    }

    @Test
    fun theFirstLetGoBeforeTheSecondComesDownIsNotAChord() {
        val c = chord()
        c.press(back, 0)
        c.release(back, 60)                // a tap of ◀◀ ...
        assertFalse(c.press(start, 100))   // ... then ▶, 100 ms after the first came down: two presses
        assertTrue(c.holds(back, 60))      // the scoreboard tap went through
        assertFalse(c.holds(start, 100))
        assertTrue(c.holds(start, 100 + window))
    }

    @Test
    fun aButtonPressedAgainWhileTheOtherOfAChordIsDownIsAPressOfItsOwn() {
        val c = chord()
        c.press(back, 0); c.press(start, 20)
        c.release(back, 100)
        assertFalse(c.press(back, 150))    // ▶ is still down, swallowed: no second chord
        assertFalse(c.holds(back, 200))
        assertTrue(c.holds(back, 150 + window))
        assertFalse(c.holds(start, 150 + window))
    }

    @Test
    fun cancelLetsGoOfEverythingHeldOrWaiting() {
        val c = chord()
        c.press(start, 0)
        c.press(back, 10)
        c.cancel()
        assertFalse(c.inChord(back))
        assertFalse(c.holds(start, 10_000))
        assertEquals(MenuChord.NOT_YET, c.nextChangeAt(0))
        // And the pair is not remembered as half a chord.
        c.press(start, 20_000)
        assertFalse(c.press(start, 20_001))
    }

    @Test
    fun elementsAreNamedByControlLayoutsIds() {
        assertEquals(back, MenuChord.buttonOf("back"))
        assertEquals(start, MenuChord.buttonOf("START"))
        assertEquals(-1, MenuChord.buttonOf("a"))
        assertTrue(ControlLayout.defaults().elements.any { MenuChord.buttonOf(it.id) == start })
        assertTrue(ControlLayout.defaults().elements.any { MenuChord.buttonOf(it.id) == back })
    }
}
