package com.mw2.recomp

import android.content.Context
import android.os.Process

/**
 * Setup carries on where it was when the system ends the app.
 *
 * The step that asks Android to install the build tools sends a player who
 * has not allowed installs from this app to Settings, and on some systems
 * (HyperOS: "[KILL UID] REQUEST_INSTALL_PACKAGES changed." and a force stop
 * from com.miui.securitycenter, aw#16 on a Poco X8 Pro) the system ends the
 * app the moment the player allows it. Everything ToolchainInstall knew about
 * the question lived in the process that was ended: the question was on no
 * screen, the session behind it was dead, and the new process had no reason
 * to ask again, so the build prompt never came back.
 *
 * So what the question needs to be asked again is kept past the process: that
 * a question was put, by which process, at which step of the setup, and
 * whether the app was allowed to install at the time. At the next start
 * [recover] finds a question put by a process that no longer exists and the
 * build tools still not installed, checks whether the app is allowed now, and
 * makes the build wanted again, which commits a new session and asks.
 *
 * The step itself is told from the device's facts (Setup.step), which survive
 * a kill; [Saved.step] only says in the log where the setup was.
 */
object SetupResume {
    /** What was kept of a question put to the player: [pid] of the process that put it, [step] the setup was at, whether the app was [allowed] to install then. */
    class Saved(val pid: Int, val step: String, val allowed: Boolean)

    enum class Action {
        /** Nothing was left pending, or the question is this process's own and is in hand. */
        NONE,

        /** The tools are installed: the question was answered while the app was away, and what is kept is cleared. */
        CLEAR,

        /** A process that is gone left a question unanswered and the tools are not installed: ask again. */
        ASK_AGAIN,
    }

    /** The decision, apart from the system: [saved] against the process [pid] and whether the build tools are installed. */
    fun decide(saved: Saved?, pid: Int, toolsInstalled: Boolean): Action = when {
        saved == null -> Action.NONE
        toolsInstalled -> Action.CLEAR
        saved.pid == pid -> Action.NONE
        else -> Action.ASK_AGAIN
    }

    private fun store(context: Context) = context.getSharedPreferences("setup-resume", Context.MODE_PRIVATE)

    private fun saved(context: Context): Saved? = store(context).let {
        if (!it.getBoolean("pending", false)) null else Saved(it.getInt("pid", 0), it.getString("step", "").orEmpty(), it.getBoolean("allowed", false))
    }

    /** The question about the build tools was put to the system by this process, [allowed] being whether the app may install packages. */
    fun questionPut(context: Context, allowed: Boolean) {
        val step = try {
            Setup.step(context).name
        } catch (_: Exception) {
            ""
        }
        store(context).edit().putBoolean("pending", true).putInt("pid", Process.myPid()).putString("step", step).putBoolean("allowed", allowed).apply()
    }

    /** The question was answered, yes or no: nothing is left to ask again. */
    fun questionAnswered(context: Context) {
        store(context).edit().clear().apply()
    }

    /**
     * At the start of a screen of the setup, or of the app: if a question the
     * ended process put is still unanswered, writes down that the app asks it
     * again and makes the build wanted, and returns true. The build itself is
     * started by what called this (GameBuildService.resumeIfInterrupted).
     */
    fun recover(context: Context): Boolean {
        val saved = saved(context) ?: return false
        // The toolchain package this app builds with, not any: an update's question is for the one that is missing.
        val tools = GameBuild.kit(context)?.let { kit -> Toolchain.find(context)?.let { kit.takes(it) } } == true
        when (decide(saved, Process.myPid(), tools)) {
            Action.NONE -> return false
            Action.CLEAR -> {
                questionAnswered(context)
                return false
            }
            Action.ASK_AGAIN -> {
                val allowed = context.packageManager.canRequestPackageInstalls()
                Trail.note(
                    context,
                    "setup: the app was ended with the question about the build tools unanswered (step ${saved.step}, " +
                        "allowed to install then: ${saved.allowed}, now: $allowed); asking again",
                )
                questionAnswered(context)
                val state = GameBuildService.State(context)
                state.wanted = true
                state.paused = false
                state.error = ""
                return true
            }
        }
    }
}
