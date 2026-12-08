package dev.ridersos.app

import android.content.Context
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.text.InputType
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.TextView

/**
 * Tiny view helpers so the screens can be built in code (no layout XML, no AndroidX).
 * Colours and type follow the unit console (moto-dash theme): near-black panels, orange accent,
 * condensed bold display type.
 */
object Ui {
    const val BG = 0xFF07080B.toInt()
    const val CARD = 0xFF12151B.toInt()
    const val CARD2 = 0xFF0C0E12.toInt()
    const val LINE = 0xFF262A33.toInt()
    const val TEXT = 0xFFF1F3F6.toInt()
    const val DIM = 0xFF8F97A4.toInt()
    const val ACCENT = 0xFFFF6A13.toInt()
    const val RED = 0xFFE0261B.toInt()
    const val GREEN = 0xFF1F9D6B.toInt()
    const val GREEN_TEXT = 0xFF34D399.toInt()
    const val AMBER = 0xFFFBBF24.toInt()
    val DISPLAY: Typeface = Typeface.create("sans-serif-condensed", Typeface.BOLD)

    fun dp(ctx: Context, v: Int) = (v * ctx.resources.displayMetrics.density).toInt()

    fun bg(color: Int, radiusDp: Int, ctx: Context, stroke: Int = 0) = GradientDrawable().apply {
        setColor(color)
        cornerRadius = dp(ctx, radiusDp).toFloat()
        if (stroke != 0) setStroke(dp(ctx, 1), stroke)
    }

    fun text(ctx: Context, s: String, sizeSp: Float = 15f, color: Int = TEXT, bold: Boolean = false) =
        TextView(ctx).apply {
            text = s
            textSize = sizeSp
            setTextColor(color)
            if (bold) typeface = Typeface.DEFAULT_BOLD
        }

    /** condensed bold, upper case: titles, numbers, buttons */
    fun display(ctx: Context, s: String, sizeSp: Float, color: Int = TEXT) = text(ctx, s, sizeSp, color).apply {
        typeface = DISPLAY
        isAllCaps = true
        letterSpacing = .04f
    }

    fun card(ctx: Context, topDp: Int = 12): LinearLayout = LinearLayout(ctx).apply {
        orientation = LinearLayout.VERTICAL
        background = bg(CARD, 16, ctx, LINE)
        val p = dp(ctx, 16)
        setPadding(p, p, p, p)
        layoutParams = LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(ctx, topDp) }
    }

    fun button(ctx: Context, label: String, color: Int, onClick: (View) -> Unit) = Button(ctx).apply {
        text = label
        textSize = 18f
        isAllCaps = true
        letterSpacing = .04f
        setTextColor(0xFFFFFFFF.toInt())
        typeface = DISPLAY
        background = bg(color, 14, ctx)
        minHeight = dp(ctx, 58)
        stateListAnimator = null
        setOnClickListener(onClick)
        layoutParams = LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(ctx, 10) }
    }

    fun field(ctx: Context, hint: String, value: String, type: Int = InputType.TYPE_CLASS_TEXT) = EditText(ctx).apply {
        this.hint = hint
        setText(value)
        inputType = type
        setTextColor(TEXT)
        setHintTextColor(DIM)
        textSize = 15f
        background = bg(CARD2, 10, ctx, LINE)
        val p = dp(ctx, 12)
        setPadding(p, p, p, p)
        layoutParams = LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(ctx, 8) }
    }

    fun label(ctx: Context, s: String) = text(ctx, s, 12f, DIM).apply {
        layoutParams = LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(ctx, 10) }
    }

    /** small stat tile: big value, caption under it */
    fun tile(ctx: Context): Pair<LinearLayout, TextView> {
        val t = LinearLayout(ctx).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            background = bg(CARD, 14, ctx, LINE)
            val p = dp(ctx, 10)
            setPadding(p, p, p, p)
        }
        val v = display(ctx, "-", 22f).apply { gravity = Gravity.CENTER }
        t.addView(v)
        return t to v
    }

    fun centered(v: TextView) = v.apply { gravity = Gravity.CENTER }

    /** Android 15 draws apps edge to edge: keep content clear of the status and navigation bars. */
    fun insetSystemBars(v: View) {
        val l = v.paddingLeft; val t = v.paddingTop; val r = v.paddingRight; val b = v.paddingBottom
        v.setOnApplyWindowInsetsListener { view, ins ->
            val top: Int; val bottom: Int
            if (android.os.Build.VERSION.SDK_INT >= 30) {
                val s = ins.getInsets(android.view.WindowInsets.Type.systemBars())
                top = s.top; bottom = s.bottom
            } else {
                @Suppress("DEPRECATION") run { top = ins.systemWindowInsetTop; bottom = ins.systemWindowInsetBottom }
            }
            view.setPadding(l, t + top, r, b + bottom)
            ins
        }
    }
}
