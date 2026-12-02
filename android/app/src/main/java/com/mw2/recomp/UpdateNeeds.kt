package com.mw2.recomp

import android.content.Context
import androidx.annotation.StringRes

/**
 * Which title update each game's setup needs, and what is said of a
 * package that is another one.
 *
 * A player whose title update was the wrong one was told "This title update
 * does not apply to this disc's default.xex", with the disc's SHA-256 equal
 * to the supported disc's (Discord C0116, C0119): the disc was never the
 * trouble. A package says which update it is in its own header, the version
 * the console wrote at 0x358 (PackageCheck.Header.version), so the setup
 * reads that before anything is patched and says plainly which update it
 * found, which the app needs and what that file is called on the console.
 *
 * Only two games play an update's executables (Dlc.takesUpdate): Advanced
 * Warfare (title update 17) and Black Ops III (title update 5). Modern
 * Warfare 2 and 3, Call of Duty 4, World at War, Black Ops and Ghosts play
 * the disc as it is and need none; Modern Warfare 2's title update 6 apps
 * download theirs. A package of the other six is "needed by no game here".
 */
object UpdateNeeds {
    /**
     * The update a game's app is built for: its [number] as the players and
     * the console call it, the [files] the console names its package by (in
     * Content\0000000000000000\<title>\000B0000), and whether the package's
     * own version field IS that number ([versionIsNumber]: seen in Black Ops
     * III's, which says 5 for title update 5). Advanced Warfare's two
     * pressings each have a package named by the disc's version, and what
     * their header's version says has not been read from a package of the
     * other number, so a package of that game is never refused by it.
     */
    class Need(val number: Int, val files: String, val versionIsNumber: Boolean)

    private val BLACK_OPS_III = Need(5, "tu00000005_00000000", versionIsNumber = true)
    private val ADVANCED_WARFARE = Need(17, "tu00000010_00000000 / tu00000015_00000000", versionIsNumber = false)

    /** The update the game with this title number needs; null for a game that plays its disc as it is. */
    fun need(titleId: Long): Need? = when (titleId) {
        0x4156091DL -> BLACK_OPS_III
        0x41560914L -> ADVANCED_WARFARE
        else -> null
    }

    /** What a title update package is to a game. */
    sealed class Verdict {
        /** The one the game needs. */
        object Fits : Verdict()

        /** [found] is not the number the game needs. */
        class Wrong(val found: Int, val need: Need) : Verdict()

        /** The game needs this update, but its header cannot tell whether this is it: the patch itself says. */
        class Unverified(val need: Need) : Verdict()

        /** The game needs no title update. */
        object NotNeeded : Verdict()
    }

    /** What the package of title update [version] is to the game [titleId]. */
    fun verdict(titleId: Long, version: Int): Verdict {
        val need = need(titleId) ?: return Verdict.NotNeeded
        return when {
            !need.versionIsNumber -> Verdict.Unverified(need)
            version == need.number -> Verdict.Fits
            else -> Verdict.Wrong(version, need)
        }
    }

    /** A string of the app and what it is formatted with, as for a disc's refusal (DiscRefusalMessage). */
    class Message(@StringRes val id: Int, val args: List<Any>)

    /**
     * The sentence for a package called [name] that is not what game [titleId]
     * needs: the update's number it is and the one needed, or that the game
     * needs none. Null for a package the game takes.
     */
    fun message(titleId: Long, name: String, version: Int): Message? = when (val verdict = verdict(titleId, version)) {
        is Verdict.Wrong -> Message(R.string.dlc_check_wrong_update, listOf(name, verdict.found, verdict.need.number, verdict.need.files))
        Verdict.NotNeeded -> Message(R.string.dlc_check_unneeded_update, listOf(name))
        is Verdict.Fits, is Verdict.Unverified -> null
    }

    /**
     * What goes after the failure of a title update that was taken (a package
     * of the right number, or one whose number cannot be told) and still
     * did not make this game's executable: which update the app needs, and
     * that a copy cut short or damaged looks the same. Null for a game with
     * no update.
     */
    fun hint(titleId: Long): Message? =
        need(titleId)?.let { Message(R.string.build_update_hint, listOf(it.number, it.files)) }

    /** [refusal], the patcher's own words, and below it [hint] in the app's language when the game has an update. */
    fun explain(context: Context, titleId: Long, refusal: String): String =
        hint(titleId)?.let { "$refusal\n\n${text(context, it)}" } ?: refusal

    fun text(context: Context, message: Message): String = context.getString(message.id, *message.args.toTypedArray())
}
