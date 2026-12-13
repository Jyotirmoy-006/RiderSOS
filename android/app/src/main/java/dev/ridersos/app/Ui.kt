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
 * Light, calm theme: soft grey canvas, white cards, one blue accent for actions, and red only
 * for the emergency itself.
 */
object Ui {
    const val BG = 0xFFF3F5F9.toInt()
    const val CARD = 0xFFFFFFFF.toInt()
    const val CARD2 = 0xFFF8FAFC.toInt()
    const val LINE = 0xFFE2E8F0.toInt()
    const val TEXT = 0xFF0F172A.toInt()
    const val DIM = 0xFF64748B.toInt()
    const val PRIMARY = 0xFF2563EB.toInt()
    const val TONAL = 0xFFE8EEF8.toInt()          // quiet button fill
    const val RED = 0xFFDC2626.toInt()
    const val RED_SOFT = 0xFFFEE2E2.toInt()
    const val GREEN = 0xFF16A34A.toInt()
    const val GREEN_TEXT = 0xFF15803D.toInt()
    const val GREEN_SOFT = 0xFFDCFCE7.toInt()
    const val AMBER = 0xFFB45309.toInt()
    val DISPLAY: Typeface = Typeface.create("sans-serif-medium", Typeface.NORMAL)
    val BOLD: Typeface = Typeface.create("sans-serif", Typeface.BOLD)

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
            if (bold) typeface = BOLD
        }

    /** titles and numbers: medium weight, sentence case */
    fun display(ctx: Context, s: String, sizeSp: Float, color: Int = TEXT) = text(ctx, s, sizeSp, color).apply {
        typeface = BOLD
    }

    /** small upper-case caption under a number or above a field */
    fun caption(ctx: Context, s: String, color: Int = DIM) = text(ctx, s, 11f, color).apply {
        typeface = DISPLAY
        isAllCaps = true
        letterSpacing = .08f
    }

    fun card(ctx: Context, topDp: Int = 12): LinearLayout = LinearLayout(ctx).apply {
        orientation = LinearLayout.VERTICAL
        background = bg(CARD, 20, ctx, LINE)
        elevation = dp(ctx, 2).toFloat()
        val p = dp(ctx, 18)
        setPadding(p, p, p, p)
        layoutParams = LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(ctx, topDp) }
    }

    /** filled button; pass [textColor] for quiet (tonal) variants */
    fun button(ctx: Context, label: String, color: Int, textColor: Int = 0xFFFFFFFF.toInt(), onClick: (View) -> Unit) = Button(ctx).apply {
        text = label
        textSize = 17f
        isAllCaps = false
        setTextColor(textColor)
        typeface = BOLD
        background = bg(color, 16, ctx)
        minHeight = dp(ctx, 56)
        stateListAnimator = null
        setOnClickListener(onClick)
        layoutParams = LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(ctx, 10) }
    }

    fun field(ctx: Context, hint: String, value: String, type: Int = InputType.TYPE_CLASS_TEXT) = EditText(ctx).apply {
        this.hint = hint
        setText(value)
        inputType = type
        setTextColor(TEXT)
        setHintTextColor(0xFF94A3B8.toInt())
        textSize = 15f
        background = bg(CARD2, 12, ctx, LINE)
        val p = dp(ctx, 14)
        setPadding(p, p, p, p)
        layoutParams = LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(ctx, 8) }
    }

    fun label(ctx: Context, s: String) = text(ctx, s, 13f, DIM).apply {
        layoutParams = LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(ctx, 14) }
    }

    /** small stat tile: big value, caption under it */
    fun tile(ctx: Context): Pair<LinearLayout, TextView> {
        val t = LinearLayout(ctx).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            background = bg(CARD, 18, ctx, LINE)
            elevation = dp(ctx, 2).toFloat()
            val p = dp(ctx, 14)
            setPadding(p, p, p, p)
        }
        val v = display(ctx, "-", 24f).apply { gravity = Gravity.CENTER }
        t.addView(v)
        return t to v
    }

    fun centered(v: TextView) = v.apply { gravity = Gravity.CENTER }

    /** dark status / navigation bar icons on the light canvas */
    @Suppress("DEPRECATION")
    fun lightBars(a: android.app.Activity) {
        var f = a.window.decorView.systemUiVisibility or View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR
        if (android.os.Build.VERSION.SDK_INT >= 26) f = f or View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR
        a.window.decorView.systemUiVisibility = f
    }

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
