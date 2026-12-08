package dev.ridersos.app

import android.app.Activity
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.view.WindowManager
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView

/** Full-screen crash countdown: one huge "I'M OK" button, readable with a helmet on. */
class AlarmActivity : Activity() {
    private lateinit var title: TextView
    private lateinit var count: TextView
    private lateinit var head: TextView
    private lateinit var ok: Button
    private lateinit var help: Button
    private lateinit var root: LinearLayout
    private val h = Handler(Looper.getMainLooper())
    private var cancelled = false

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
        root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER_HORIZONTAL
            setBackgroundColor(Ui.RED)
            val p = Ui.dp(this@AlarmActivity, 24)
            setPadding(p, p * 2, p, p)
        }
        title = Ui.centered(Ui.text(this, "CRASH DETECTED", 30f, 0xFFFFFFFF.toInt(), true))
        count = Ui.centered(Ui.text(this, "15", 120f, 0xFFFFFFFF.toInt(), true))
        head = Ui.centered(Ui.text(this, "", 17f, 0xFFFFFFFF.toInt()))
        root.addView(title)
        root.addView(count)
        root.addView(head)
        ok = Ui.button(this, "I'M OK", 0xFF111111.toInt()) {
            cancelled = true
            RideService.send(this, RideService.ACTION_OK)
            head.text = "Cancelling ..."
        }.apply {
            textSize = 34f
            minHeight = Ui.dp(this@AlarmActivity, 150)
            layoutParams = LinearLayout.LayoutParams(-1, Ui.dp(this@AlarmActivity, 170)).apply {
                topMargin = Ui.dp(this@AlarmActivity, 28)
            }
        }
        root.addView(ok)
        help = Ui.button(this, "Send help now", 0xFF7A1F22.toInt()) {
            RideService.send(this, RideService.ACTION_SOS)
        }
        root.addView(help)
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
                title.text = "CRASH DETECTED"
                count.text = "%.0f".format(Math.ceil(StateBus.remaining.toDouble()))
                head.text = if (cancelled) "Cancelling ..." else
                    "Calling for help when this reaches 0.\nTap I'M OK if you are fine."
                ok.text = "I'M OK"
                help.visibility = android.view.View.VISIBLE
            }
            UnitState.DISPATCHED -> {
                title.text = "HELP IS BEING CALLED"
                count.text = "SOS"
                head.text = "Your location was sent to your emergency contacts" +
                    (if (StateBus.smsSent > 0) " (${StateBus.smsSent} SMS sent)." else ".") +
                    "\nTap below if you are OK - they will be told."
                ok.text = "I'M OK - CANCEL"
                help.visibility = android.view.View.GONE
            }
            else -> finish()
        }
    }
}
