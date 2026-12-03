package com.mw2.recomp

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Color
import android.graphics.Typeface
import android.os.Bundle
import android.view.Gravity
import android.view.View
import android.view.ViewGroup
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity
import java.io.File
import java.util.Locale
import kotlin.concurrent.thread

/**
 * What the Achievements screen and the game's own menu page say of a title's
 * achievements (Achievements.kt reads them).
 */
object AchievementLines {
    /** One row, in words. */
    class Line(
        val name: String,
        val description: String,
        /** "25G", empty where the game gives no score. */
        val score: String,
        /** "Earned 2 Dec 2026, 7:45 AM"; empty for one not earned. */
        val earned: String,
        val icon: File?,
        val iconShown: Boolean,
        val dimmed: Boolean,
    )

    /** "N of M · X of Y G". */
    fun summary(context: Context, listing: Achievements.Listing): String =
        context.getString(
            R.string.achievements_summary,
            listing.earned, listing.achievements.size, listing.gamerscore, listing.totalGamerscore,
        )

    fun lines(context: Context, listing: Achievements.Listing, locale: Locale): List<Line> =
        listing.achievements.map { a ->
            val shown = Achievements.present(
                a, context.getString(R.string.achievement_secret), context.getString(R.string.achievement_secret_hint),
            )
            val date = Achievements.dateText(a.earnedAt ?: 0L, locale)
            Line(
                name = shown.name,
                description = shown.description,
                score = if (a.gamerscore > 0) String.format(Locale.ROOT, "%dG", a.gamerscore) else "",
                earned = when {
                    !a.earned -> ""
                    date.isEmpty() -> context.getString(R.string.achievement_earned)
                    else -> context.getString(R.string.achievement_earned_on, date)
                },
                icon = a.icon,
                iconShown = shown.iconShown,
                dimmed = shown.dimmed,
            )
        }

    /** The listing of the game in [gameDirectory], in the app's language; null before the game has written names.toml. */
    fun read(context: Context, gameDirectory: String): Achievements.Listing? =
        Achievements.read(
            Achievements.folder(gameDirectory), Title.titleId,
            Achievements.language(context.resources.configuration.locales[0]),
        )
}

/**
 * The Achievements screen: the game's achievements with their pictures, the
 * earned ones first (the newest at the top), then those still to earn
 * dimmed; a secret one says only that it is one until it is earned. The
 * header counts them and their gamerscore.
 *
 * It reads what the game keeps in its folder's achievements/ and so needs no
 * run: names.toml is written when the game starts, and until it has been the
 * screen says to start the game once.
 */
class AchievementsActivity : AppCompatActivity() {
    private lateinit var summary: TextView
    private lateinit var message: TextView
    private lateinit var list: LinearLayout

    private val density by lazy { resources.displayMetrics.density }
    private fun dp(value: Int): Int = (value * density).toInt()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        title = getString(R.string.achievements_title)
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(Color.rgb(11, 18, 32))
            setPadding(dp(20), dp(16), dp(20), dp(12))
        }
        root.addView(TextView(this).apply {
            text = getString(R.string.achievements_title)
            setTextColor(Color.WHITE)
            textSize = 20f
            typeface = Typeface.DEFAULT_BOLD
        })
        summary = TextView(this).apply {
            setTextColor(Color.rgb(255, 122, 26))
            textSize = 14f
            typeface = Typeface.DEFAULT_BOLD
            setPadding(0, dp(4), 0, dp(8))
        }
        root.addView(summary)
        message = TextView(this).apply {
            setTextColor(Color.rgb(200, 208, 216))
            textSize = 14f
            setPadding(0, dp(12), 0, 0)
            visibility = View.GONE
        }
        root.addView(message)
        list = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        root.addView(
            ScrollView(this).apply { addView(list) },
            LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f),
        )
        setContentView(root)
    }

    override fun onResume() {
        super.onResume()
        val prefs = Prefs(this)
        val gameDirectory = prefs.gameDirectory.ifEmpty { File(getExternalFilesDir(null) ?: filesDir, "game").absolutePath }
        val locale = resources.configuration.locales[0]
        thread(name = "achievements", isDaemon = true) {
            val listing = AchievementLines.read(this, gameDirectory)
            val lines = listing?.let { AchievementLines.lines(this, it, locale) }.orEmpty()
            // Pictures decoded here, not where the rows are made: the screen's own thread has a list to draw.
            val pictures = HashMap<File, Bitmap>()
            for (line in lines) {
                val file = line.icon
                if (line.iconShown && file != null && file.isFile) BitmapFactory.decodeFile(file.path)?.let { pictures[file] = it }
            }
            runOnUiThread {
                if (isFinishing || isDestroyed) return@runOnUiThread
                show(listing, lines, pictures)
            }
        }
    }

    private fun show(listing: Achievements.Listing?, lines: List<AchievementLines.Line>, pictures: Map<File, Bitmap>) {
        list.removeAllViews()
        summary.text = listing?.let { AchievementLines.summary(this, it) }.orEmpty()
        summary.visibility = if (listing == null || listing.achievements.isEmpty()) View.GONE else View.VISIBLE
        message.visibility = View.GONE
        if (listing == null || listing.achievements.isEmpty()) {
            message.setText(if (listing == null) R.string.achievements_none else R.string.achievements_empty)
            message.visibility = View.VISIBLE
            return
        }
        for (line in lines) list.addView(row(line, pictures))
    }

    private fun row(line: AchievementLines.Line, pictures: Map<File, Bitmap>): View {
        val row = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundResource(R.drawable.bg_card)
            setPadding(dp(10), dp(8), dp(12), dp(8))
            // Locked ones are greyed out as a whole: the picture, the texts and the score.
            alpha = if (line.dimmed) 0.5f else 1f
        }
        val picture = ImageView(this).apply {
            val bitmap = line.icon?.let { pictures[it] }
            if (bitmap != null) setImageBitmap(bitmap) else setBackgroundColor(Color.argb(110, 120, 128, 140))
            scaleType = ImageView.ScaleType.FIT_CENTER
        }
        row.addView(picture, LinearLayout.LayoutParams(dp(56), dp(56)).apply { marginEnd = dp(12) })
        val texts = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        texts.addView(TextView(this).apply {
            text = line.name
            setTextColor(Color.WHITE)
            textSize = 16f
            typeface = Typeface.DEFAULT_BOLD
        })
        if (line.description.isNotEmpty()) {
            texts.addView(TextView(this).apply {
                text = line.description
                setTextColor(Color.rgb(200, 208, 216))
                textSize = 13f
            })
        }
        row.addView(texts, LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f))
        val side = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.END
        }
        if (line.score.isNotEmpty()) {
            side.addView(TextView(this).apply {
                text = line.score
                setTextColor(Color.rgb(142, 214, 84))
                textSize = 16f
                typeface = Typeface.DEFAULT_BOLD
                gravity = Gravity.END
            })
        }
        if (line.earned.isNotEmpty()) {
            side.addView(TextView(this).apply {
                text = line.earned
                setTextColor(Color.rgb(160, 168, 180))
                textSize = 11f
                gravity = Gravity.END
            })
        }
        row.addView(side, LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT).apply { marginStart = dp(12) })
        return row.also {
            it.layoutParams = LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
                .apply { bottomMargin = dp(6) }
        }
    }
}
