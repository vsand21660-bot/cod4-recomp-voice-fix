package com.mw2.recomp

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * The shaders counter (ShaderProgress.kt): the numbers of the player's
 * screenshots ("Shaders: 712 / 703 (101%)", "301 / 301 (100%)", "shader 99%"
 * for a whole run) and the cases around them. What the runtime counts is
 * tests/warmup_progress_test.cpp's.
 */
class ShaderProgressTest {

    private fun reading(queued: Int, completed: Int) = ShaderProgress.read(queued, completed)!!

    @Test
    fun moreCompiledThanCountedIsNotOverAHundredPercent() {
        // aw#4: 712 done of 703. Built before the first frame had been added to one side only.
        val r = reading(703, 712)
        assertEquals(703, r.done)
        assertEquals(703, r.total)
        assertEquals(100, r.percent)
        assertTrue(r.complete)
        // And by any amount: a counter from an older runtime library, a count that raced its reader.
        assertEquals(100, reading(10, 4_000_000).percent)
        assertEquals(0, reading(10, -5).percent)
    }

    @Test
    fun theLastOneIsOneHundredPercentAndNotBefore() {
        // MW2's "301 / 301 (100%)": complete, the one-line counter hides.
        assertTrue(reading(301, 301).complete)
        assertEquals(100, reading(301, 301).percent)
        // One short is 99%, however many there are: rounded down, never up.
        assertEquals(99, reading(703, 702).percent)
        assertFalse(reading(703, 702).complete)
        assertEquals(99, reading(100_000, 99_999).percent)
        assertFalse(reading(100_000, 99_999).complete)
        assertEquals(0, reading(703, 0).percent)
    }

    @Test
    fun aListThatCouldNotAllBeBuiltEndsWhereTheRuntimeSaysItDid() {
        // A cache an older version wrote: the runtime now counts an item whose shaders are gone, or that the
        // driver refused, or that a draw had built already, as dealt with. Its numbers end equal, and so does this.
        val total = 300 + 120 + 40 + 25
        assertEquals(100, reading(total, total).percent)
        assertTrue(reading(total, total).complete)
        // The runtime that stopped one short (what the players saw) is what this cannot mend: it stays 99%.
        assertEquals(99, reading(total, total - 1).percent)
    }

    @Test
    fun nothingGivenIsNothingToShow() {
        assertNull(ShaderProgress.read(0, 0))
        assertNull(ShaderProgress.read(0, 12))
        assertNull(ShaderProgress.read(-1, 0))
        assertNotNull(ShaderProgress.read(1, 0))
    }

    @Test
    fun theTotalChangesInARun() {
        // The list's 200 are done...
        val first = reading(200, 200)
        assertTrue(first.complete)
        // ...a level the player has not been in asks for 50 more: back to 80%, and the counter is shown again...
        val entered = reading(250, 200)
        assertEquals(80, entered.percent)
        assertFalse(entered.complete)
        // ...the done count is read a moment before the total (or after): never over...
        assertEquals(100, reading(250, 251).percent)
        assertEquals(250, reading(250, 251).done)
        // ...and the total read before the 50 were added, with the done count after them, is held to it.
        assertEquals(200, reading(200, 230).done)
        // The 50 are dealt with: 100% again.
        assertTrue(reading(250, 250).complete)
    }
}
