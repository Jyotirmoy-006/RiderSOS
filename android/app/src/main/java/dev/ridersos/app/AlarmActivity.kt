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

/** Full-screen crash countdown: a countdown ring and one huge "I'M OK" button, usable with gloves on. */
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
        window.statusBarColor = 0xFFB0140C.toInt()
        window.navigationBarColor = 0xFF8E0E08.toInt()
        val dp = { v: Int -> Ui.dp(this, v) }
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER_HORIZONTAL
            background = GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM, intArrayOf(0xFFD4200F.toInt(), 0xFFB0140C.toInt(), 0xFF8E0E08.toInt()))
            setPadding(dp(22), dp(40), dp(22), dp(22))
        }
        title = Ui.centered(Ui.display(this, "Crash detected", 32f, 0xFFFFFFFF.toInt()))
        ring = RingView(this).apply {
            layoutParams = LinearLayout.LayoutParams(dp(220), dp(220)).apply { topMargin = dp(22) }
        }
        head = Ui.centered(Ui.text(this, "", 16f, 0xFFFFFFFF.toInt())).apply {
            layoutParams = LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(16) }
        }
        root.addView(title)
        root.addView(ring)
        root.addView(head)
        root.addView(View(this).apply { layoutParams = LinearLayout.LayoutParams(1, 0, 1f) })
        ok = Ui.button(this, "I'M OK", 0xFF111111.toInt()) {
            cancelled = true
            RideService.send(this, RideService.ACTION_OK)
            head.text = "Cancelling ..."
        }.apply {
            textSize = 40f
            background = Ui.bg(0xFF0E0F12.toInt(), 22, this@AlarmActivity)
            layoutParams = LinearLayout.LayoutParams(-1, dp(150))
        }
        root.addView(ok)
        help = Ui.button(this, "Send help now", 0x00000000) {
            RideService.send(this, RideService.ACTION_SOS)
        }.apply {
            background = Ui.bg(0x22000000, 16, this@AlarmActivity, 0xCCFFFFFF.toInt())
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
                    "Calling for help when this reaches 0.\nTap I'M OK if you are fine."
                ok.text = "I'M OK"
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
                } + "\nTap below if you are OK - they will be told."
                ok.text = "I'M OK - cancel"
                help.visibility = View.GONE
            }
            else -> finish()
        }
    }
}
