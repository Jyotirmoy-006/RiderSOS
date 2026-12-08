package dev.ridersos.app

import android.Manifest
import android.app.Activity
import android.content.pm.PackageManager
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.text.InputType
import android.view.MotionEvent
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.Switch
import android.widget.TextView
import android.widget.Toast

class MainActivity : Activity() {
    private lateinit var prefs: Prefs
    private lateinit var stateView: TextView
    private lateinit var headView: TextView
    private lateinit var liveView: TextView
    private lateinit var linkView: TextView
    private lateinit var rideBtn: Button
    private lateinit var sosBtn: Button
    private val h = Handler(Looper.getMainLooper())
    private var sosDownAt = 0L

    private val tick = object : Runnable {
        override fun run() {
            refresh()
            h.postDelayed(this, 200)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        prefs = Prefs(this)
        window.statusBarColor = Ui.BG
        window.navigationBarColor = Ui.BG
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(Ui.BG)
            val p = Ui.dp(this@MainActivity, 18)
            setPadding(p, p, p, p)
        }
        root.addView(Ui.text(this, "RiderSOS", 28f, Ui.TEXT, true))
        root.addView(Ui.text(this, "Crash-call unit for two-wheelers - rider companion", 13f, Ui.DIM))

        // status card
        val st = Ui.card(this)
        stateView = Ui.text(this, "NOT CONNECTED", 26f, Ui.DIM, true)
        headView = Ui.text(this, "Start a ride to connect to the unit.", 15f, Ui.TEXT)
        liveView = Ui.text(this, "", 14f, Ui.DIM)
        linkView = Ui.text(this, "", 12f, Ui.DIM)
        st.addView(stateView)
        st.addView(headView)
        st.addView(liveView)
        st.addView(linkView)
        root.addView(st)

        rideBtn = Ui.button(this, "Start ride", Ui.GREEN) { toggleRide() }
        root.addView(rideBtn)
        sosBtn = Ui.button(this, "Hold 2 s for SOS", 0xFF7A1F22.toInt()) {}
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
        root.addView(sosBtn)

        // setup card
        val su = Ui.card(this)
        su.addView(Ui.text(this, "Rider & unit", 17f, Ui.TEXT, true))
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
            layoutParams = LinearLayout.LayoutParams(-1, -2).apply { topMargin = Ui.dp(this@MainActivity, 12) }
        }
        su.addView(rec)
        su.addView(Ui.button(this, "Save", 0xFF2B3240.toInt()) {
            prefs.unit = fUnit.text.toString()
            prefs.rider = fName.text.toString()
            prefs.blood = fBlood.text.toString()
            prefs.notes = fNotes.text.toString()
            prefs.contacts = fContacts.text.toString()
            prefs.record = rec.isChecked
            Toast.makeText(this, "Saved. Restart the ride to apply.", Toast.LENGTH_SHORT).show()
        })
        root.addView(su)

        val about = Ui.card(this)
        about.addView(Ui.text(this, "How this works", 15f, Ui.TEXT, true))
        about.addView(Ui.text(this,
            "The crash decision is made by the RiderSOS unit (QNX real-time OS), not by this phone. " +
            "During the prototype the phone is the unit's sensor head (accelerometer, gyroscope, GPS), " +
            "its alarm, and its cellular modem: when the unit calls for help, this phone sends the SMS " +
            "with your location to your emergency contacts. Keep the phone firmly mounted on the bike.",
            13f, Ui.DIM))
        root.addView(about)

        setContentView(ScrollView(this).apply { setBackgroundColor(Ui.BG); addView(root) })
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
        rideBtn.text = if (StateBus.riding) "Stop ride" else "Start ride"
        rideBtn.background = Ui.bg(if (StateBus.riding) 0xFF3A4150.toInt() else Ui.GREEN, 12, this)
        val fresh = SystemClock.elapsedRealtime() - StateBus.lastUnitMsgMs < 2000
        val s = if (StateBus.riding && StateBus.linkUp && fresh) StateBus.unitState else -1
        stateView.text = UnitState.name(s)
        stateView.setTextColor(UnitState.color(s))
        headView.text = when {
            !StateBus.riding -> "Start a ride to connect to the unit."
            !StateBus.linkUp -> "Looking for the unit at ${prefs.unit} ... ${StateBus.linkError ?: ""}"
            else -> StateBus.headline
        }
        liveView.text = if (s >= 0)
            "unit: ${UnitState.detNames.getOrElse(StateBus.detState) { "?" }} | tilt ${"%.0f".format(StateBus.tilt)}° | " +
            "${"%.2f".format(StateBus.g)} g | ${"%.0f".format(StateBus.kmh)} km/h"
        else ""
        val gps = if (StateBus.gpsAcc >= 0) "GPS ±${"%.0f".format(StateBus.gpsAcc)} m" else "GPS searching"
        linkView.text = if (StateBus.riding)
            "phone sensors ${"%.0f".format(StateBus.rateHz)} Hz | $gps | SMS sent ${StateBus.smsSent}" +
            (StateBus.recording?.let { "\nrecording ${it.substringAfterLast('/')}" } ?: "")
        else ""
    }
}
