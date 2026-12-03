package com.mw2.recomp

import android.app.Activity
import android.content.ActivityNotFoundException
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.provider.Settings

/**
 * The build tools' install question that Android never shows, or that is never
 * answered (aw#16 on HyperOS, bo3#3 on a TECNO with Android 15 -- "could not
 * install the build tools: Android did not answer the install" after 444 s --
 * aw#17 and others). The build stops, and the only button was Retry, which asks
 * the same question the same way. Players who installed `recomp-toolchain.apk`
 * (release tag toolchain-v3 on yassinsolim/mw3-recomp) by hand got through.
 *
 * The screen (SetupActivity.showBuild, BuildActivity.show) is told by [stateOf]
 * from facts that outlive the process, and in the two stuck states offers three
 * things ([Button]): Try again (asks Android again), Open install settings (the
 * per-app "install unknown apps" switch for this app) and Install by hand (the
 * official download in the browser, and two lines of steps). When the app comes
 * back to the front and finds the tools installed, it carries on by itself
 * ([carryOnIfInstalled]): the question and session left over are dropped
 * and the build starts again.
 *
 * What SetupResume does for HyperOS ending the app when the player allows installs
 * stays as it was: it asks again when a process that put the question is gone.
 */
object ToolsHelp {

    /**
     * How long Android's question may wait for the player before the screen says it may not be getting
     * through. Long enough for a player who is sent to Settings and back; short enough that nobody waits
     * a quarter of an hour at a question that is not on their screen.
     */
    const val PATIENCE_MS = 90_000L

    enum class State {
        /** Nothing is wrong with the tools: installed, being fetched, or not asked for yet. */
        QUIET,

        /** Android's question is on its way to the player, for less than [PATIENCE_MS]. */
        WAITING,

        /** Android did not install the tools: refused, or never answered. */
        STUCK_FAILED,

        /** Android's question has waited [PATIENCE_MS] or more for an answer. */
        STUCK_UNANSWERED,

        /** The tools are installed (by hand) and a failure or a question is left over from before: the build carries on. */
        CARRY_ON,
    }

    /** What the state is told from. [refused]: ToolchainInstall.refused is set. [questionOpenMs]: ToolchainInstall.questionOpenMs. */
    data class Facts(
        val toolsInstalled: Boolean,
        val buildRunning: Boolean,
        val refused: Boolean,
        val questionOpenMs: Long?,
    )

    fun stateOf(facts: Facts): State = when {
        facts.toolsInstalled && !facts.buildRunning && (facts.refused || facts.questionOpenMs != null) -> State.CARRY_ON
        facts.toolsInstalled || facts.buildRunning -> State.QUIET
        facts.refused -> State.STUCK_FAILED
        facts.questionOpenMs != null -> if (facts.questionOpenMs >= PATIENCE_MS) State.STUCK_UNANSWERED else State.WAITING
        else -> State.QUIET
    }

    fun stuck(state: State): Boolean = state == State.STUCK_FAILED || state == State.STUCK_UNANSWERED

    enum class Button { TRY_AGAIN, OPEN_SETTINGS, BY_HAND }

    enum class Effect {
        /** Starts the build again: a new session, a new question. */
        RESTART_BUILD,

        /** Shows Android's question again (ToolchainInstall.askAgain). */
        ASK_AGAIN,

        /** The per-app "install unknown apps" screen for this app. */
        OPEN_INSTALL_SETTINGS,

        /** The official download of the toolchain package, in the browser. */
        OPEN_DOWNLOAD,
    }

    /**
     * What a button does in [state]; nothing outside the two stuck states. [tryAgainBefore] is how often Try again
     * was pressed in this stuck episode: Android's question shown again is the first try for a question that is
     * waiting, and where that did not bring it up, the next try makes a new one.
     */
    fun press(state: State, button: Button, tryAgainBefore: Int = 0): Effect? {
        if (!stuck(state)) return null
        return when (button) {
            Button.TRY_AGAIN -> when {
                state == State.STUCK_FAILED -> Effect.RESTART_BUILD
                tryAgainBefore == 0 -> Effect.ASK_AGAIN
                else -> Effect.RESTART_BUILD
            }
            Button.OPEN_SETTINGS -> Effect.OPEN_INSTALL_SETTINGS
            Button.BY_HAND -> Effect.OPEN_DOWNLOAD
        }
    }

    // ---- the system side -------------------------------------------------------

    private fun installed(context: Context, kit: GameBuild.Kit): Boolean =
        Toolchain.present(context) && Toolchain.find(context)?.let { kit.takes(it) } == true

    /**
     * The facts now. Whether the package is installed is read (the package's file is opened) only where something is
     * left over from a failed or unanswered install: the state is QUIET either way where nothing is, and the screens
     * ask twice a second.
     */
    fun facts(context: Context, kit: GameBuild.Kit): Facts {
        val refused = ToolchainInstall.refused(context) != null
        val question = ToolchainInstall.questionOpenMs()
        return Facts(
            toolsInstalled = (refused || question != null) && installed(context, kit),
            buildRunning = GameBuild.progress.running,
            refused = refused,
            questionOpenMs = question,
        )
    }

    /** The state now; QUIET for an app without a build kit. */
    fun stateNow(context: Context): State = GameBuild.kit(context)?.let { stateOf(facts(context, it)) } ?: State.QUIET

    /** Where "Install by hand" goes: the release's own file (setup/toolchain.json), as the build downloads it. */
    fun downloadUrl(kit: GameBuild.Kit): String = BuildConfig.TOOLCHAIN_URL.ifEmpty { kit.toolchainDownload }

    /** Does what [effect] says, from [activity] that is in front. */
    fun apply(activity: Activity, effect: Effect) {
        val context = activity.applicationContext
        when (effect) {
            Effect.RESTART_BUILD -> {
                Trail.note(context, "setup: the player asks for the build tools again")
                ToolchainInstall.reset(context)
                ToolchainInstall.clearRefused(context)
                GameBuildService.start(context, automatic = false)
            }
            Effect.ASK_AGAIN -> {
                Trail.note(context, "setup: the player asks for Android's question again")
                ToolchainInstall.askAgain(activity)
            }
            Effect.OPEN_INSTALL_SETTINGS -> {
                Trail.note(context, "setup: the player opens the install unknown apps setting")
                val own = Uri.parse("package:${activity.packageName}")
                open(activity, Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, own)) ||
                    open(activity, Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, own))
            }
            Effect.OPEN_DOWNLOAD -> {
                val kit = GameBuild.kit(context) ?: return
                Trail.note(context, "setup: the player installs the build tools by hand (${downloadUrl(kit)})")
                open(activity, Intent(Intent.ACTION_VIEW, Uri.parse(downloadUrl(kit))))
            }
        }
    }

    private fun open(activity: Activity, intent: Intent): Boolean = try {
        activity.startActivity(intent)
        true
    } catch (_: ActivityNotFoundException) {
        false
    } catch (_: SecurityException) {
        false
    }

    /**
     * When a screen of the app comes to the front, or the setup looks again: the tools are installed now (by
     * hand, from the browser or the file manager) and what Android left of the question is still there, or
     * the build stopped for it. The leftovers are dropped and the build carries on by itself. True when it did.
     * Cheap where nothing is left over: two preference reads.
     */
    fun carryOnIfInstalled(context: Context): Boolean {
        if (ToolchainInstall.refused(context) == null && ToolchainInstall.questionOpenMs() == null) return false
        val kit = GameBuild.kit(context) ?: return false
        if (stateOf(facts(context, kit)) != State.CARRY_ON) return false
        Trail.note(context, "setup: the build tools are installed now (by hand); the build carries on")
        ToolchainInstall.reset(context)
        ToolchainInstall.clearRefused(context)
        val state = GameBuildService.State(context)
        // What the player paused stays paused.
        if (state.paused) return true
        state.error = ""
        GameBuildService.start(context, state.automatic)
        return true
    }
}
