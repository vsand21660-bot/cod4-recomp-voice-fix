package com.mw2.recomp

import android.content.Context

/**
 * What a failed setup says first when the disc is the cause: a disc that is
 * not the supported one made a title update that does not apply, an
 * executable that is not the disc's own, a game code that does not match.
 * Those failures say it in technical words ("This title update does not
 * apply to this disc's default.xex."), and players whose copy was another
 * pressing, or damaged, took them for a fault of the app.
 *
 * The SHA-256 of the image against the supported disc's (DiscHash) tells:
 * when it is known and differs, the message leads with a plain sentence that
 * names the release the app supports, the technical reason below it; when
 * the comparison is still running, it says so rather than guess; when the
 * image is the supported disc byte for byte, or was never compared (an image
 * of another layout, which the setup's size check has already warned of), the
 * failure is not blamed on the disc and the message is the failure's own.
 */
object WrongDisc {

    /** What leads the message. */
    enum class Lead {
        /** Nothing: the failure is told as it is. */
        NONE,

        /** The SHA-256 of an image is known and is not the supported disc's. */
        UNSUPPORTED,

        /** An image's SHA-256 is still being compared. */
        CHECKING,
    }

    /**
     * Which lead goes with a setup failure ([failed]) for the images it
     * concerns, whose SHA-256 verdicts are [verdicts] (null: not known),
     * while the comparison [checking] is running or not. An image known to
     * differ wins over one still being read.
     */
    fun lead(failed: Boolean, verdicts: List<DiscHash.Verdict?>, checking: Boolean): Lead = when {
        !failed -> Lead.NONE
        DiscHash.Verdict.DIFFERS in verdicts -> Lead.UNSUPPORTED
        checking && null in verdicts -> Lead.CHECKING
        else -> Lead.NONE
    }

    /** [technical] with what leads it above it, as the player reads it. */
    fun text(lead: String?, technical: String): String = if (lead == null) technical else "$lead\n\n$technical"

    /** Which lead goes with a failed setup that concerns [images], by what DiscHash found so far. */
    fun kind(images: List<String>): Lead =
        lead(true, images.filter { it.isNotEmpty() }.map { DiscHash.found[it] }, DiscHash.running)

    /** The sentence for [lead], in the app's language; null for none. */
    fun sentence(context: Context, lead: Lead): String? {
        val release = context.getString(R.string.disc_release)
        return when (lead) {
            Lead.NONE -> null
            Lead.UNSUPPORTED -> context.getString(R.string.wrong_disc_lead, release)
            Lead.CHECKING -> context.getString(R.string.wrong_disc_checking, release)
        }
    }

    /** [technical], the failure's own message, with what leads it for a setup that concerns [images] above it. */
    fun explain(context: Context, images: List<String>, technical: String): String =
        text(sentence(context, kind(images)), technical)

    /** Whether a refusal of an image can be the disc's doing, so that the disc is compared: not one of an image that cannot be read or of a full storage. */
    fun concerns(refusal: DiscRefusal): Boolean = refusal !is DiscRefusal.Unreadable && refusal !is DiscRefusal.NoSpace

    /** The images the game is set up from: what the failure of a setup that took them concerns. */
    fun setUpImages(prefs: Prefs): List<String> = listOf(prefs.discImage, prefs.installDiscImage).filter { it.isNotEmpty() }
}
