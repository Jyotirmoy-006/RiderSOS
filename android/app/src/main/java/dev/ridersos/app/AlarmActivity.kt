package dev.ridersos.app

import android.app.Activity
import android.graphics.drawable.GradientDrawable
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.view.View
import android.view.WindowManager
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView

/** Full-screen crash countdown: a countdown ring and one huge "I'm OK" button, usable with gloves on. */
class AlarmActivity : Activity() {
    private lateinit var title: TextView
    private lateinit var ring: RingView
    private lateinit var head: TextView
    private lateinit var ok: Button
    private lateinit var help: Button
    private val h = Handler(Looper.getMainLooper())
    private var cancelled = false
    private var total = 0f

    private val tick = object : Runnable {
        override fun run() {
            refresh()
            h.postDelayed(this, 100)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        setShowWhenLocked(true)
        setTurnScreenOn(true)
        window.statusBarColor = 0xFFFFF1F2.toInt()
        window.navigationBarColor = 0xFFFFFFFF.toInt()
        Ui.lightBars(this)
        val dp = { v: Int -> Ui.dp(this, v) }
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER_HORIZONTAL
            background = GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM, intArrayOf(0xFFFFF1F2.toInt(), 0xFFFFFFFF.toInt()))
            setPadding(dp(24), dp(36), dp(24), dp(24))
        }
        val badge = TextView(this).apply {
            text = "EMERGENCY"; textSize = 12f; setTextColor(Ui.RED); typeface = Ui.DISPLAY; letterSpacing = .14f
            gravity = Gravity.CENTER
            background = Ui.bg(Ui.RED_SOFT, 20, this@AlarmActivity)
            setPadding(dp(14), dp(6), dp(14), dp(6))
        }
        title = Ui.centered(Ui.display(this, "Crash detected", 30f, Ui.TEXT)).apply {
            layoutParams = LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(14) }
        }
        ring = RingView(this).apply {
            layoutParams = LinearLayout.LayoutParams(dp(240), dp(240)).apply { topMargin = dp(24) }
        }
        head = Ui.centered(Ui.text(this, "", 16f, Ui.DIM)).apply {
            layoutParams = LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(20) }
            setLineSpacing(0f, 1.15f)
        }
        root.addView(badge)
        root.addView(title)
        root.addView(ring)
        root.addView(head)
        root.addView(View(this).apply { layoutParams = LinearLayout.LayoutParams(1, 0, 1f) })
        ok = Ui.button(this, "I'm OK", Ui.GREEN) {
            cancelled = true
            RideService.send(this, RideService.ACTION_OK)
            head.text = "Cancelling ..."
        }.apply {
            textSize = 30f
            background = Ui.bg(Ui.GREEN, 24, this@AlarmActivity)
            layoutParams = LinearLayout.LayoutParams(-1, dp(120))
        }
        root.addView(ok)
        help = Ui.button(this, "Send help now", Ui.CARD, Ui.RED) {
            RideService.send(this, RideService.ACTION_SOS)
        }.apply {
            background = Ui.bg(Ui.CARD, 18, this@AlarmActivity, 0xFFFCA5A5.toInt())
            layoutParams = LinearLayout.LayoutParams(-1, dp(58)).apply { topMargin = dp(12) }
        }
        root.addView(help)
        Ui.insetSystemBars(root)
        setContentView(root)
    }

    override fun onResume() {
        super.onResume()
        h.post(tick)
    }

    override fun onPause() {
        super.onPause()
        h.removeCallbacks(tick)
    }

    private fun refresh() {
        when (StateBus.unitState) {
            UnitState.COUNTDOWN -> {
                val rem = StateBus.remaining
                if (rem > total) total = rem
                title.text = "Crash detected"
                ring.label = "%.0f".format(Math.ceil(rem.toDouble()))
                ring.fraction = if (total > 0) rem / total else 1f
                head.text = if (cancelled) "Cancelling ..." else
                    "Calling for help when this reaches 0.\nTap I'm OK if you are fine."
                ok.text = "I'm OK"
                help.visibility = View.VISIBLE
            }
            UnitState.DISPATCHED -> {
                title.text = "Help is being called"
                ring.label = "SOS"
                ring.fraction = 0f
                head.text = when {
                    StateBus.smsSent > 0 -> "Message sent to ${StateBus.smsSent} of ${StateBus.smsTotal} contact(s)" +
                        (if (StateBus.smsFailed > 0) ", ${StateBus.smsFailed} failed" else "") + ". Delivery is not confirmed."
                    StateBus.smsFailed > 0 -> "The message could NOT be sent (no signal or SMS permission). Call for help yourself."
                    else -> "Sending the message to your contacts ..."
                } + "\nTap below if you are OK. They will be told."
                ok.text = "I'm OK, cancel"
                help.visibility = View.GONE
            }
            else -> finish()
        }
    }
}
