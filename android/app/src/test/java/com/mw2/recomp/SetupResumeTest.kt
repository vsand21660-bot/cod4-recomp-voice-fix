package com.mw2.recomp

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * A system that ends the app when the player allows it to install packages
 * (HyperOS: "[KILL UID] REQUEST_INSTALL_PACKAGES changed.", aw#16) leaves the
 * question about the build tools behind with the process that put it. The
 * next start asks again, and nothing is asked twice or for no reason.
 */
class SetupResumeTest {
    private val gone = SetupResume.Saved(pid = 100, step = "BUILD", allowed = false)

    @Test
    fun aQuestionLeftByAProcessThatIsGoneIsAskedAgain() {
        assertEquals(SetupResume.Action.ASK_AGAIN, SetupResume.decide(gone, pid = 200, toolsInstalled = false))
        // Whether the app was allowed to install when it was asked does not change that: Android asks only "Install?" now, or sends to Settings once more.
        assertEquals(
            SetupResume.Action.ASK_AGAIN,
            SetupResume.decide(SetupResume.Saved(pid = 100, step = "BUILD", allowed = true), pid = 200, toolsInstalled = false),
        )
    }

    @Test
    fun theQuestionOfThisProcessIsInHand() {
        assertEquals(SetupResume.Action.NONE, SetupResume.decide(gone, pid = 100, toolsInstalled = false))
    }

    @Test
    fun nothingPendingIsNothing() {
        assertEquals(SetupResume.Action.NONE, SetupResume.decide(null, pid = 200, toolsInstalled = false))
        assertEquals(SetupResume.Action.NONE, SetupResume.decide(null, pid = 200, toolsInstalled = true))
    }

    @Test
    fun aQuestionThatWasAnsweredWhileTheAppWasAwayIsClearedNotAsked() {
        assertEquals(SetupResume.Action.CLEAR, SetupResume.decide(gone, pid = 200, toolsInstalled = true))
        assertEquals(SetupResume.Action.CLEAR, SetupResume.decide(gone, pid = 100, toolsInstalled = true))
    }

    @Test
    fun theAbortOfAnAbandonedSessionIsNotTheAnswerToTheNewOne() {
        // The new session is 41; the one the ended process left, 40, is abandoned when it is made and answers as aborted.
        assertFalse(ToolchainInstall.isCurrent(from = 40, session = 41))
        assertTrue(ToolchainInstall.isCurrent(from = 41, session = 41))
        // No session in hand: a late answer is nobody's.
        assertFalse(ToolchainInstall.isCurrent(from = 40, session = -1))
        // The system did not say which: taken as the one in hand, as before.
        assertTrue(ToolchainInstall.isCurrent(from = -1, session = 41))
    }
}
