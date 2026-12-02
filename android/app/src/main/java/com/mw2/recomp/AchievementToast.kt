package com.mw2.recomp

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.LinearGradient
import android.graphics.Paint
import android.graphics.Path
import android.graphics.RectF
import android.graphics.Shader
import android.graphics.Typeface
import android.text.Layout
import android.text.StaticLayout
import android.text.TextDirectionHeuristics
import android.text.TextPaint
import android.text.TextUtils
import android.view.View
import java.io.File
import java.util.Locale
import kotlin.math.ceil
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt

/**
 * The achievement popup's picture (runtime/toast.h): a dark box with the
 * achievement's icon at one end, "Achievement unlocked" and the gamerscore on
 * its first line and the achievement's name under them. The runtime lays it
 * over the top of the game's picture, scaled to a twelfth of its height
 * (toast::HeightFor), so it is drawn here at a fixed [HEIGHT] and as wide as
 * its texts need.
 *
 * Android's own text layout draws the texts, which is why this is the app's
 * and not the runtime's: it has the letters of every language the app has and
 * shapes Arabic right to left. In a right-to-left language the whole box is
 * turned over: the icon at the right, the texts starting there, the
 * gamerscore at the left end.
 */
object AchievementToast {
    /** Pixels tall; the runtime scales it to the screen. */
    const val HEIGHT = 180

    /** Never wider than this many heights, so a long name is cut with an ellipsis. */
    const val MOST_HEIGHTS = 8.5f

    /** Nor narrower. */
    const val LEAST_HEIGHTS = 3.6f

    /** The box's rim and its fill, which darkens downwards: the console's look, not its pictures. */
    private val RIM = Color.argb(240, 118, 122, 130)
    private val FILL_TOP = Color.argb(238, 52, 54, 60)
    private val FILL_BOTTOM = Color.argb(238, 20, 21, 24)
    private val HEADER = Color.rgb(192, 197, 204)
    private val SCORE = Color.rgb(142, 214, 84)

    /** One line of [text] in [width] pixels, cut with an ellipsis where it does not fit. */
    private class Line(val layout: StaticLayout, val width: Int)

    private fun line(text: String, paint: TextPaint, available: Int, rtl: Boolean): Line {
        val clean = text.replace('\n', ' ').replace('\r', ' ')
        val wanted = min(ceil(Layout.getDesiredWidth(clean, paint)).toInt(), available).coerceAtLeast(1)
        val layout = StaticLayout.Builder.obtain(clean, 0, clean.length, paint, wanted)
            .setMaxLines(1)
            .setEllipsize(TextUtils.TruncateAt.END)
            .setAlignment(Layout.Alignment.ALIGN_NORMAL)
            .setTextDirection(if (rtl) TextDirectionHeuristics.RTL else TextDirectionHeuristics.LTR)
            .setIncludePad(false)
            .build()
        return Line(layout, wanted)
    }

    private fun paint(size: Float, colour: Int, bold: Boolean) = TextPaint(Paint.ANTI_ALIAS_FLAG).apply {
        textSize = size
        color = colour
        typeface = if (bold) Typeface.DEFAULT_BOLD else Typeface.DEFAULT
    }

    /**
     * The popup for [name] of [gamerscore] points ([gamerscore] 0: none said),
     * with [icon] at one end when there is one. [rtl] turns the box over, for
     * a right-to-left language.
     */
    fun compose(header: String, name: String, gamerscore: Int, icon: Bitmap?, rtl: Boolean): Bitmap {
        val h = HEIGHT.toFloat()
        val pad = h * 0.14f
        val side = h - 2 * pad
        val textStart = if (icon != null) pad + side + h * 0.16f else h * 0.24f
        val endPad = h * 0.24f
        val gap = h * 0.30f
        val textMost = (h * MOST_HEIGHTS - textStart - endPad).toInt()

        val headerPaint = paint(h * 0.22f, HEADER, bold = false)
        val scorePaint = paint(h * 0.24f, SCORE, bold = true)
        val namePaint = paint(h * 0.30f, Color.WHITE, bold = true)

        val score = if (gamerscore > 0) line(String.format(Locale.ROOT, "%dG", gamerscore), scorePaint, textMost / 3, rtl) else null
        val first = line(header, headerPaint, textMost - (score?.let { it.width + gap.toInt() } ?: 0), rtl)
        val second = line(name, namePaint, textMost, rtl)

        val content = max(first.width + (score?.let { gap + it.width } ?: 0f), second.width.toFloat())
        val width = (textStart + content + endPad).coerceIn(h * LEAST_HEIGHTS, h * MOST_HEIGHTS).roundToInt() and 1.inv()
        val bitmap = Bitmap.createBitmap(width, HEIGHT, Bitmap.Config.ARGB_8888)
        val canvas = Canvas(bitmap)
        val w = width.toFloat()

        // The box: a rim, and inside it a grey that darkens downwards.
        val radius = h * 0.2f
        val rim = max(1f, h / 60f)
        val box = Paint(Paint.ANTI_ALIAS_FLAG)
        box.color = RIM
        canvas.drawRoundRect(RectF(0f, 0f, w, h), radius, radius, box)
        box.shader = LinearGradient(0f, 0f, 0f, h, FILL_TOP, FILL_BOTTOM, Shader.TileMode.CLAMP)
        canvas.drawRoundRect(RectF(rim, rim, w - rim, h - rim), radius - rim, radius - rim, box)

        // Everything below is laid out for left to right and turned over at the end for the other.
        fun at(x: Float, itemWidth: Float): Float = if (rtl) w - x - itemWidth else x

        if (icon != null) {
            val x = at(pad, side)
            val round = h * 0.08f
            val clip = Path().apply { addRoundRect(RectF(x, pad, x + side, pad + side), round, round, Path.Direction.CW) }
            canvas.save()
            canvas.clipPath(clip)
            val filter = Paint(Paint.ANTI_ALIAS_FLAG or Paint.FILTER_BITMAP_FLAG)
            canvas.drawBitmap(icon, null, RectF(x, pad, x + side, pad + side), filter)
            canvas.restore()
        }

        fun draw(item: Line, x: Float, baseline: Float) {
            canvas.save()
            canvas.translate(at(x, item.width.toFloat()), baseline - item.layout.getLineBaseline(0))
            item.layout.draw(canvas)
            canvas.restore()
        }
        draw(first, textStart, h * 0.43f)
        if (score != null) draw(score, w - endPad - score.width, h * 0.43f)
        draw(second, textStart, h * 0.80f)
        return bitmap
    }

    /**
     * The popup for achievement [id] of the game in [folder] (its achievements/):
     * its name and icon from names.toml in the app's language, else [fallbackName]
     * (the game's own, which the runtime sent) and no icon.
     */
    fun forAchievement(context: Context, folder: File, titleId: Long, id: Int, fallbackName: String, gamerscore: Int): Bitmap {
        val locale = context.resources.configuration.locales[0]
        val found = Achievements.find(folder, titleId, Achievements.language(locale), id)
        val icon = found?.icon?.takeIf { it.isFile }?.let { BitmapFactory.decodeFile(it.path) }
        try {
            return compose(
                context.getString(R.string.achievement_unlocked),
                found?.name?.takeIf { it.isNotEmpty() } ?: fallbackName,
                gamerscore,
                icon,
                TextUtils.getLayoutDirectionFromLocale(locale) == View.LAYOUT_DIRECTION_RTL,
            )
        } finally {
            icon?.recycle()
        }
    }

    /** BGRA as nativeShowToast takes it: each pixel as the int Bitmap.getPixels gives, straight alpha. */
    fun pixels(bitmap: Bitmap): IntArray {
        val out = IntArray(bitmap.width * bitmap.height)
        bitmap.getPixels(out, 0, bitmap.width, 0, 0, bitmap.width, bitmap.height)
        return out
    }
}
