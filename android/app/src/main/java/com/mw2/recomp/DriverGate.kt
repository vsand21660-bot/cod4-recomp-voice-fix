package com.mw2.recomp

/**
 * Whether a run is started on the driver the app has selected, or the
 * player is told first that the app's own test of it failed.
 *
 * Cases C0127 and C0132: a Mali-G57 MC2 on the system driver r32p1 drew
 * the self-test's textures black ("the green texture came out #000000, not
 * #00FF00"); the launcher said so in a dialog and left Play enabled, and the
 * game started on that driver and showed a black screen. The verdicts are
 * Prefs.driverVerdicts': "ok", "good", or "fail: <why>".
 *
 * A player may start on a driver that failed (the test can be wrong, and a
 * phone the app has no answer for is theirs to try): once, for that very
 * failure, which is remembered (Prefs.driverAccepted).
 */
object DriverGate {

    sealed class Decision {
        /** Nothing is known against the driver, or the player has taken the risk for this very failure. */
        object Start : Decision()

        /** The driver failed ([why], in English): the player is told before the run. */
        class Ask(val why: String) : Decision()
    }

    private const val FAIL = "fail"

    /** What a failed verdict says went wrong ("fail: <why>"), or null where the verdict is not a failure. */
    fun failure(verdict: String?): String? {
        if (verdict == null || !verdict.startsWith(FAIL)) return null
        return verdict.removePrefix(FAIL).trimStart(':', ' ').ifEmpty { "it failed" }
    }

    /**
     * [verdict] is what the phone has found out about the driver in use;
     * [accepted] is the failure the player has already said to start on
     * anyway ("" for none).
     */
    fun decide(verdict: String?, accepted: String): Decision {
        val why = failure(verdict) ?: return Decision.Start
        return if (accepted == why) Decision.Start else Decision.Ask(why)
    }

    /**
     * The verdict to keep for a driver whose run's first frames were judged a
     * picture (FrameWatch.Verdict.GOOD): "good", unless a failure is written
     * down against it. The frames are judged by a look twice a second at a
     * 64 by 36 sample, a failed self-test by drawing the test frame and
     * comparing it pixel by pixel, and the first must not undo the second:
     * in C0138 (Black Ops III, a Mali-G57 MC2 at r32p1) the log read "driver
     * self-test system: FAILED: the green texture came out #000000" and,
     * three lines on, "driver result system: good", which sent the gate
     * ([decide]) to [Decision.Start] for good. A failure goes when the
     * driver is tested again and passes (DriverAuto.test), or the player
     * says the picture is fine (GameActivity.showPictureWrong): their word
     * is theirs, and the failed test stays in the checks' lines.
     */
    fun afterFirstFrames(verdict: String?): String = if (failure(verdict) != null) verdict!! else "good"

    /** The first clause of a reason, for a dialog: the rest of it is for the log. */
    fun plain(why: String): String = why.substringBefore(';').trim()
}
