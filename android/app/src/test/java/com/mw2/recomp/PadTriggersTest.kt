package com.mw2.recomp

import android.view.KeyEvent
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

/**
 * The triggers of a controller whose L2 and R2 are keys (bo1#1, a Retroid
 * Pocket 5: the bumpers worked, the triggers did nothing) and of one whose
 * triggers are axes.
 */
class PadTriggersTest {
    @Test
    fun theTwoTriggerKeysAreTheTwoTriggers() {
        assertEquals(PadTriggers.LEFT, PadTriggers.sideOf(KeyEvent.KEYCODE_BUTTON_L2))
        assertEquals(PadTriggers.RIGHT, PadTriggers.sideOf(KeyEvent.KEYCODE_BUTTON_R2))
        // The bumpers and every other key are not.
        assertNull(PadTriggers.sideOf(KeyEvent.KEYCODE_BUTTON_L1))
        assertNull(PadTriggers.sideOf(KeyEvent.KEYCODE_BUTTON_R1))
        assertNull(PadTriggers.sideOf(KeyEvent.KEYCODE_BUTTON_A))
    }

    @Test
    fun aKeyIsAFullTriggerUntilItComesUp() {
        val triggers = PadTriggers()
        assertEquals(0, triggers.value(PadTriggers.LEFT))
        triggers.key(PadTriggers.LEFT, true)
        assertEquals(255, triggers.value(PadTriggers.LEFT))
        assertEquals("the other trigger is its own", 0, triggers.value(PadTriggers.RIGHT))
        triggers.key(PadTriggers.RIGHT, true)
        assertEquals(255, triggers.value(PadTriggers.RIGHT))
        triggers.key(PadTriggers.LEFT, false)
        assertEquals(0, triggers.value(PadTriggers.LEFT))
        assertEquals(255, triggers.value(PadTriggers.RIGHT))
        triggers.key(PadTriggers.RIGHT, false)
        assertEquals(0, triggers.value(PadTriggers.RIGHT))
    }

    @Test
    fun theAnalogPathIsKept() {
        val triggers = PadTriggers()
        triggers.axis(PadTriggers.LEFT, 0.5f)
        assertEquals(127, triggers.value(PadTriggers.LEFT))
        triggers.axis(PadTriggers.LEFT, 1f)
        assertEquals(255, triggers.value(PadTriggers.LEFT))
        triggers.axis(PadTriggers.LEFT, 0f)
        assertEquals(0, triggers.value(PadTriggers.LEFT))
        // Out of range, as a worn pad may report.
        triggers.axis(PadTriggers.RIGHT, 1.4f)
        assertEquals(255, triggers.value(PadTriggers.RIGHT))
        triggers.axis(PadTriggers.RIGHT, -0.2f)
        assertEquals(0, triggers.value(PadTriggers.RIGHT))
    }

    @Test
    fun aHeldKeyIsNotLetGoByAnAxisReportOfZero() {
        // Every stick movement is a motion event that carries the trigger axes at rest.
        val triggers = PadTriggers()
        triggers.key(PadTriggers.LEFT, true)
        triggers.axis(PadTriggers.LEFT, 0f)
        assertEquals(255, triggers.value(PadTriggers.LEFT))
        triggers.key(PadTriggers.LEFT, false)
        assertEquals(0, triggers.value(PadTriggers.LEFT))
    }

    @Test
    fun aPadThatSendsBothIsTheLargerOfTheTwo() {
        val triggers = PadTriggers()
        triggers.axis(PadTriggers.RIGHT, 0.4f)
        triggers.key(PadTriggers.RIGHT, true)
        assertEquals(255, triggers.value(PadTriggers.RIGHT))
        triggers.key(PadTriggers.RIGHT, false)
        assertEquals("the axis is still what it was", 102, triggers.value(PadTriggers.RIGHT))
    }

    @Test
    fun releaseLetsGoOfBoth() {
        val triggers = PadTriggers()
        triggers.key(PadTriggers.LEFT, true)
        triggers.axis(PadTriggers.RIGHT, 1f)
        triggers.release()
        assertEquals(0, triggers.value(PadTriggers.LEFT))
        assertEquals(0, triggers.value(PadTriggers.RIGHT))
    }
}
