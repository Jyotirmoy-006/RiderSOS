package dev.ridersos.app

import android.Manifest
import android.app.Activity
import android.content.pm.PackageManager
import android.graphics.Typeface
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.text.InputType
import android.text.SpannableString
import android.text.Spanned
import android.text.style.ForegroundColorSpan
import android.view.Gravity
import android.view.MotionEvent
import android.view.View
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.Switch
import android.widget.TextView
import android.widget.Toast

/**
 * Rider screen, same layout as the phone on the unit console: ride map, unit status, live
 * numbers, ride + SOS buttons. Rider profile and unit address sit in a folded settings card.
 */
class MainActivity : Activity() {
    private lateinit var prefs: Prefs
    private lateinit var chip: TextView
    private lateinit var stateView: TextView
    private lateinit var headView: TextView
    private lateinit var tiltV: TextView
    private lateinit var gV: TextView
    private lateinit var gpsV: TextView
    private lateinit var linkView: TextView
    private lateinit var rideBtn: Button
    private lateinit var sosBtn: Button
    private lateinit var settings: LinearLayout
    private val h = Handler(Looper.getMainLooper())
    private var sosDownAt = 0L

    private val tick = object : Runnable {
        override fun run() {
            refresh()
            h.postDelayed(this, 100)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        prefs = Prefs(this)
        window.statusBarColor = Ui.BG
        window.navigationBarColor = Ui.BG
        Ui.lightBars(this)
        val dp = { v: Int -> Ui.dp(this, v) }
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(Ui.BG)
            setPadding(dp(16), dp(14), dp(16), dp(22))
        }

        // header: logo + RiderSOS, ride chip on the right
        val head = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        head.addView(TextView(this).apply {
            text = "+"; textSize = 20f; setTextColor(0xFFFFFFFF.toInt()); typeface = Typeface.DEFAULT_BOLD; gravity = Gravity.CENTER
            background = Ui.bg(Ui.RED, 10, this@MainActivity)
            layoutParams = LinearLayout.LayoutParams(dp(32), dp(32)).apply { rightMargin = dp(10) }
        })
        head.addView(TextView(this).apply {
            text = "RiderSOS"; textSize = 22f; setTextColor(Ui.TEXT); typeface = Ui.BOLD
            layoutParams = LinearLayout.LayoutParams(0, -2, 1f)
        })
        chip = TextView(this).apply {
            text = "Off"; textSize = 13f; setTextColor(Ui.DIM); typeface = Ui.DISPLAY
            setPadding(dp(14), dp(6), dp(14), dp(6)); background = Ui.bg(Ui.TONAL, 20, this@MainActivity)
        }
        head.addView(chip)
        root.addView(head)

        // map
        root.addView(RideMapView(this).apply {
            layoutParams = LinearLayout.LayoutParams(-1, dp(270)).apply { topMargin = dp(16) }
        })

        // status
        val st = Ui.card(this)
        stateView = Ui.display(this, "Not connected", 28f, Ui.DIM)
        headView = Ui.text(this, "Start a ride to connect to the unit.", 14f, Ui.DIM).apply { setPadding(0, dp(4), 0, 0) }
        st.addView(stateView); st.addView(headView)
        root.addView(st)

        // live numbers
        val tiles = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            layoutParams = LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(10) }
        }
        fun addTile(caption: String): TextView {
            val (t, v) = Ui.tile(this)
            t.addView(Ui.caption(this, caption).apply { gravity = Gravity.CENTER; setPadding(0, dp(4), 0, 0) })
            t.layoutParams = LinearLayout.LayoutParams(0, -2, 1f).apply { if (tiles.childCount > 0) leftMargin = dp(8) }
            tiles.addView(t)
            return v
        }
        tiltV = addTile("Tilt"); gV = addTile("G"); gpsV = addTile("GPS")
        root.addView(tiles)

        // ride + SOS side by side
        val row = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            layoutParams = LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(2) }
        }
        rideBtn = Ui.button(this, "Start ride", Ui.PRIMARY) { toggleRide() }.apply {
            layoutParams = LinearLayout.LayoutParams(0, dp(60), 1f).apply { topMargin = dp(12) }
        }
        sosBtn = Ui.button(this, "Hold for SOS", Ui.RED) {}.apply {
            layoutParams = LinearLayout.LayoutParams(0, dp(60), 1f).apply { topMargin = dp(12); leftMargin = dp(12) }
        }
        sosBtn.setOnTouchListener { v, e ->
            when (e.action) {
                MotionEvent.ACTION_DOWN -> { sosDownAt = SystemClock.elapsedRealtime(); v.isPressed = true }
                MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> {
                    v.isPressed = false
                    if (sosDownAt > 0 && SystemClock.elapsedRealtime() - sosDownAt >= 2000) manualSos()
                    sosDownAt = 0
                }
            }
            true
        }
        row.addView(rideBtn); row.addView(sosBtn)
        root.addView(row)
        linkView = Ui.text(this, "", 12f, Ui.DIM).apply {
            layoutParams = LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(10) }
        }
        root.addView(linkView)

        // settings (folded)
        val toggle = Ui.button(this, "Rider & unit settings", Ui.CARD, Ui.TEXT) {}.apply { background = Ui.bg(Ui.CARD, 16, this@MainActivity, Ui.LINE); layoutParams = LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(14) } }
        root.addView(toggle)
        settings = Ui.card(this, 8).apply { visibility = View.GONE }
        toggle.setOnClickListener { settings.visibility = if (settings.visibility == View.GONE) View.VISIBLE else View.GONE }
        val su = settings
        su.addView(Ui.label(this, "Unit address (USB: 127.0.0.1:7000 with adb reverse, Wi-Fi: laptop-ip:7000)"))
        val fUnit = Ui.field(this, "192.168.1.20:7000", prefs.unit, InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_URI)
        su.addView(fUnit)
        su.addView(Ui.label(this, "Rider name"))
        val fName = Ui.field(this, "Name shown to helpers", prefs.rider, InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_CAP_WORDS)
        su.addView(fName)
        su.addView(Ui.label(this, "Blood group"))
        val fBlood = Ui.field(this, "e.g. B+", prefs.blood)
        su.addView(fBlood)
        su.addView(Ui.label(this, "Medical notes (allergies, conditions)"))
        val fNotes = Ui.field(this, "e.g. diabetic, allergic to penicillin", prefs.notes)
        su.addView(fNotes)
        su.addView(Ui.label(this, "Emergency contacts (phone numbers, comma separated)"))
        val fContacts = Ui.field(this, "+919876543210,+14155550100", prefs.contacts, InputType.TYPE_CLASS_PHONE)
        su.addView(fContacts)
        val rec = Switch(this).apply {
            text = "Record rides for the Crash Lab (.rsl files)"
            setTextColor(Ui.TEXT)
            isChecked = prefs.record
            layoutParams = LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(12) }
        }
        su.addView(rec)
        su.addView(Ui.button(this, "Save", Ui.PRIMARY) {
            prefs.unit = fUnit.text.toString()
            prefs.rider = fName.text.toString()
            prefs.blood = fBlood.text.toString()
            prefs.notes = fNotes.text.toString()
            prefs.contacts = fContacts.text.toString()
            prefs.record = rec.isChecked
            Toast.makeText(this, "Saved. Restart the ride to apply.", Toast.LENGTH_SHORT).show()
        })
        su.addView(Ui.text(this,
            "The crash decision is made by the RiderSOS unit (QNX real-time OS), not by this phone. " +
            "In the prototype the phone is the unit's sensor head (accelerometer, gyroscope, GPS), its alarm " +
            "and its modem: when the unit calls for help, this phone sends the SMS with your location to your " +
            "emergency contacts. Keep the phone firmly mounted on the bike.", 12f, Ui.DIM).apply {
            layoutParams = LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(12) }
        })
        root.addView(settings)

        setContentView(ScrollView(this).apply { setBackgroundColor(Ui.BG); addView(root); Ui.insetSystemBars(this) })
        askPermissions()
    }

    override fun onResume() {
        super.onResume()
        h.post(tick)
    }

    override fun onPause() {
        super.onPause()
        h.removeCallbacks(tick)
    }

    private fun askPermissions() {
        val want = mutableListOf(Manifest.permission.ACCESS_FINE_LOCATION, Manifest.permission.ACCESS_COARSE_LOCATION,
            Manifest.permission.SEND_SMS)
        if (Build.VERSION.SDK_INT >= 33) want.add(Manifest.permission.POST_NOTIFICATIONS)
        val missing = want.filter { checkSelfPermission(it) != PackageManager.PERMISSION_GRANTED }
        if (missing.isNotEmpty()) requestPermissions(missing.toTypedArray(), 1)
    }

    private fun toggleRide() {
        if (StateBus.riding) {
            RideService.send(this, RideService.ACTION_STOP)
        } else {
            if (checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) != PackageManager.PERMISSION_GRANTED) {
                Toast.makeText(this, "Location permission is needed for crash detection.", Toast.LENGTH_LONG).show()
                askPermissions()
                return
            }
            if (prefs.contacts.isBlank()) {
                Toast.makeText(this, "Add at least one emergency contact first.", Toast.LENGTH_LONG).show()
            }
            RideService.send(this, RideService.ACTION_START)
        }
        h.postDelayed({ refresh() }, 300)
    }

    private fun manualSos() {
        if (!StateBus.linkUp) {
            Toast.makeText(this, "Not connected to the unit.", Toast.LENGTH_LONG).show()
            return
        }
        RideService.send(this, RideService.ACTION_SOS)
        Toast.makeText(this, "SOS sent to the unit.", Toast.LENGTH_SHORT).show()
    }

    private fun refresh() {
        val riding = StateBus.riding
        rideBtn.text = if (riding) "Stop ride" else "Start ride"
        rideBtn.background = Ui.bg(if (riding) Ui.TONAL else Ui.PRIMARY, 16, this)
        rideBtn.setTextColor(if (riding) Ui.TEXT else 0xFFFFFFFF.toInt())
        chip.text = if (riding) "Riding" else "Off"
        chip.setTextColor(if (riding) Ui.GREEN_TEXT else Ui.DIM)
        chip.background = Ui.bg(if (riding) Ui.GREEN_SOFT else Ui.TONAL, 20, this)
        val fresh = SystemClock.elapsedRealtime() - StateBus.lastUnitMsgMs < 2000
        val s = if (riding && StateBus.linkUp && fresh) StateBus.unitState else -1
        stateView.text = when (s) {
            UnitState.ARMED -> "Protected"
            -1 -> if (riding) "Connecting" else "Not riding"
            else -> UnitState.name(s)
        }
        stateView.setTextColor(if (s == -1) Ui.DIM else UnitState.color(s))
        headView.text = when {
            !riding -> "Start a ride to connect to the unit."
            !StateBus.linkUp -> "Looking for the unit at ${prefs.unit} ... ${StateBus.linkError ?: ""}"
            else -> StateBus.headline
        }
        tiltV.text = if (s >= 0) "%.0f°".format(StateBus.tilt) else "-"
        gV.text = if (s >= 0) "%.1f".format(StateBus.g) else "-"
        gpsV.text = if (StateBus.gpsAcc in 0f..500f) "±%.0fm".format(StateBus.gpsAcc) else "-"
        // hold-to-SOS progress on the button itself
        val held = if (sosDownAt > 0) SystemClock.elapsedRealtime() - sosDownAt else 0L
        sosBtn.text = if (held > 0) (if (held >= 2000) "Release to send" else "Hold %.1f s".format((2000 - held) / 1000f)) else "Hold for SOS"
        linkView.text = if (riding)
            "Sensors ${"%.0f".format(StateBus.rateHz)} Hz to the unit · SMS sent ${StateBus.smsSent}, failed ${StateBus.smsFailed}" +
            (StateBus.recording?.let { " · recording ${it.substringAfterLast('/')}" } ?: "")
        else "The unit decides; this phone is its sensor head, alarm and SMS modem."
    }
}
