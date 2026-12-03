package com.mw2.recomp

import com.mw2.recomp.ToolsHelp.Button
import com.mw2.recomp.ToolsHelp.Effect
import com.mw2.recomp.ToolsHelp.Facts
import com.mw2.recomp.ToolsHelp.State
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * The build tools' install question that Android never shows or nobody answers (ToolsHelp): when the setup says
 * so and offers Try again, Open install settings and Install by hand, and when it carries on by itself. The
 * players: aw#16 (HyperOS), bo3#3 (a TECNO, Android 15: "Android did not answer the install" after 444 s), aw#17.
 */
class ToolsHelpTest {

    private fun facts(
        installed: Boolean = false,
        running: Boolean = false,
        refused: Boolean = false,
        question: Long? = null,
    ) = Facts(toolsInstalled = installed, buildRunning = running, refused = refused, questionOpenMs = question)

    private val patience = ToolsHelp.PATIENCE_MS

    @Test
    fun nothingIsWrongWhileTheToolsAreFetchedOrInstalled() {
        assertEquals(State.QUIET, ToolsHelp.stateOf(facts()))
        assertEquals(State.QUIET, ToolsHelp.stateOf(facts(running = true)))
        assertEquals(State.QUIET, ToolsHelp.stateOf(facts(installed = true)))
        assertEquals(State.QUIET, ToolsHelp.stateOf(facts(installed = true, running = true)))
    }

    @Test
    fun aQuestionThatIsWaitingBecomesStuckAfterThePatience() {
        assertEquals(State.WAITING, ToolsHelp.stateOf(facts(question = 0)))
        assertEquals(State.WAITING, ToolsHelp.stateOf(facts(question = patience - 1)))
        assertEquals(State.STUCK_UNANSWERED, ToolsHelp.stateOf(facts(question = patience)))
        assertEquals(State.STUCK_UNANSWERED, ToolsHelp.stateOf(facts(question = 10 * patience)))
    }

    @Test
    fun anInstallThatFailedOrWasNeverAnsweredIsStuck() {
        // ToolchainInstall.refused: "Android did not answer the install", or the installer's own refusal.
        assertEquals(State.STUCK_FAILED, ToolsHelp.stateOf(facts(refused = true)))
        // A retry under way is not: the player has pressed a button and the build is at it.
        assertEquals(State.QUIET, ToolsHelp.stateOf(facts(refused = true, running = true)))
    }

    @Test
    fun theToolsInstalledByHandCarryTheBuildOn() {
        assertEquals(State.CARRY_ON, ToolsHelp.stateOf(facts(installed = true, refused = true)))
        assertEquals(State.CARRY_ON, ToolsHelp.stateOf(facts(installed = true, question = 5_000)))
        assertEquals(State.CARRY_ON, ToolsHelp.stateOf(facts(installed = true, question = patience * 3)))
        // Not while a build is at work with them: it has found them.
        assertEquals(State.QUIET, ToolsHelp.stateOf(facts(installed = true, refused = true, running = true)))
    }

    @Test
    fun onlyTheTwoStuckStatesOfferTheButtons() {
        for (state in State.values()) {
            val stuck = state == State.STUCK_FAILED || state == State.STUCK_UNANSWERED
            assertEquals(stuck, ToolsHelp.stuck(state))
            for (button in Button.values()) assertEquals("$state $button", stuck, ToolsHelp.press(state, button) != null)
        }
    }

    @Test
    fun tryAgainStartsTheBuildAgainAfterAFailure() {
        assertEquals(Effect.RESTART_BUILD, ToolsHelp.press(State.STUCK_FAILED, Button.TRY_AGAIN))
        assertEquals(Effect.RESTART_BUILD, ToolsHelp.press(State.STUCK_FAILED, Button.TRY_AGAIN, tryAgainBefore = 4))
    }

    @Test
    fun tryAgainShowsAndroidsQuestionAgainFirstAndMakesAnotherIfThatDidNotHelp() {
        assertEquals(Effect.ASK_AGAIN, ToolsHelp.press(State.STUCK_UNANSWERED, Button.TRY_AGAIN, tryAgainBefore = 0))
        assertEquals(Effect.RESTART_BUILD, ToolsHelp.press(State.STUCK_UNANSWERED, Button.TRY_AGAIN, tryAgainBefore = 1))
        assertEquals(Effect.RESTART_BUILD, ToolsHelp.press(State.STUCK_UNANSWERED, Button.TRY_AGAIN, tryAgainBefore = 2))
    }

    @Test
    fun theOtherTwoButtonsOpenSettingsAndTheDownloadInEitherStuckState() {
        for (state in listOf(State.STUCK_FAILED, State.STUCK_UNANSWERED)) {
            assertEquals(Effect.OPEN_INSTALL_SETTINGS, ToolsHelp.press(state, Button.OPEN_SETTINGS))
            assertEquals(Effect.OPEN_DOWNLOAD, ToolsHelp.press(state, Button.BY_HAND))
        }
    }

    @Test
    fun aTecnoWithNoQuestionOnItsScreenGetsThroughByHand() {
        // The question is put to the system and nothing shows (bo3#3). The screen waits, offers the three ways, the player
        // installs recomp-toolchain.apk from the browser, and coming back the build is on again by itself.
        var f = facts(question = 2_000)
        assertEquals(State.WAITING, ToolsHelp.stateOf(f))
        f = facts(question = patience + 1)
        assertEquals(State.STUCK_UNANSWERED, ToolsHelp.stateOf(f))
        assertEquals(Effect.OPEN_DOWNLOAD, ToolsHelp.press(ToolsHelp.stateOf(f), Button.BY_HAND))
        // Back in the app, the package installed, the question still there in this process.
        f = facts(installed = true, question = patience + 60_000)
        assertEquals(State.CARRY_ON, ToolsHelp.stateOf(f))
        // The build is running again: nothing is left to say.
        assertEquals(State.QUIET, ToolsHelp.stateOf(facts(installed = true, running = true)))
    }

    @Test
    fun aHyperOsPhoneThatEndedTheAppIsNotStuckWhileSetupResumeAsksAgain() {
        // The process that put the question was ended (SetupResume): in the new one there is no question and no
        // refusal until the build asks again, so the screen says nothing of it.
        assertEquals(State.QUIET, ToolsHelp.stateOf(facts()))
        assertEquals(State.WAITING, ToolsHelp.stateOf(facts(question = 1_000)))
    }

    @Test
    fun anInstallThatFailedAndWasThenDoneByHandCarriesOnAndCleansUp() {
        val failed = facts(refused = true)
        assertEquals(State.STUCK_FAILED, ToolsHelp.stateOf(failed))
        assertFalse(ToolsHelp.stateOf(failed) == State.CARRY_ON)
        assertEquals(State.CARRY_ON, ToolsHelp.stateOf(failed.copy(toolsInstalled = true)))
        // After the carry-on the refusal is gone (ToolchainInstall.clearRefused): quiet.
        assertEquals(State.QUIET, ToolsHelp.stateOf(facts(installed = true)))
        assertNull(ToolsHelp.press(State.QUIET, Button.TRY_AGAIN))
        assertTrue(ToolsHelp.PATIENCE_MS in 30_000L..300_000L)
    }
}
