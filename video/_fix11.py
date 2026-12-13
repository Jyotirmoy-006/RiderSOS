p = '../android/app/src/main/java/dev/ridersos/app/MainActivity.kt'
s = open(p, encoding='utf-8').read()
def rep(a, b):
    global s
    assert a in s, a[:80]
    s = s.replace(a, b)

rep("window.statusBarColor = Ui.BG\n        window.navigationBarColor = Ui.BG",
    "window.statusBarColor = Ui.BG\n        window.navigationBarColor = Ui.BG\n        Ui.lightBars(this)")
# header
a = s.index("        // header: shield")
b = s.index("        // map")
s = s[:a] + '''        // header: logo + RiderSOS, ride chip on the right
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

''' + s[b:]
rep("layoutParams = LinearLayout.LayoutParams(-1, dp(270)).apply { topMargin = dp(14) }", "layoutParams = LinearLayout.LayoutParams(-1, dp(270)).apply { topMargin = dp(16) }")
rep('stateView = Ui.display(this, "Not connected", 26f, Ui.DIM)', 'stateView = Ui.display(this, "Not connected", 28f, Ui.DIM)')
rep('headView = Ui.text(this, "Start a ride to connect to the unit.", 14f, Ui.DIM)', 'headView = Ui.text(this, "Start a ride to connect to the unit.", 14f, Ui.DIM).apply { setPadding(0, dp(4), 0, 0) }')
rep("t.addView(Ui.display(this, caption, 11f, Ui.DIM).apply { gravity = Gravity.CENTER })", "t.addView(Ui.caption(this, caption).apply { gravity = Gravity.CENTER; setPadding(0, dp(4), 0, 0) })")
rep("rideBtn = Ui.button(this, \"Start ride\", Ui.GREEN) { toggleRide() }", "rideBtn = Ui.button(this, \"Start ride\", Ui.PRIMARY) { toggleRide() }")
rep("layoutParams = LinearLayout.LayoutParams(0, dp(60), 1f).apply { topMargin = dp(10) }", "layoutParams = LinearLayout.LayoutParams(0, dp(60), 1f).apply { topMargin = dp(12) }")
rep("layoutParams = LinearLayout.LayoutParams(0, dp(60), 1f).apply { topMargin = dp(10); leftMargin = dp(10) }", "layoutParams = LinearLayout.LayoutParams(0, dp(60), 1f).apply { topMargin = dp(12); leftMargin = dp(12) }")
rep('val toggle = Ui.button(this, "Rider & unit settings", Ui.CARD) {}.apply { setTextColor(Ui.DIM) }', 'val toggle = Ui.button(this, "Rider & unit settings", Ui.CARD, Ui.TEXT) {}.apply { background = Ui.bg(Ui.CARD, 16, this@MainActivity, Ui.LINE); layoutParams = LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(14) } }')
rep('su.addView(Ui.button(this, "Save", 0xFF2B3240.toInt()) {', 'su.addView(Ui.button(this, "Save", Ui.PRIMARY) {')
rep('rideBtn.text = if (riding) "Stop ride" else "Start ride"\n        rideBtn.background = Ui.bg(if (riding) 0xFF2B3240.toInt() else Ui.GREEN, 14, this)',
    'rideBtn.text = if (riding) "Stop ride" else "Start ride"\n        rideBtn.background = Ui.bg(if (riding) Ui.TONAL else Ui.PRIMARY, 16, this)\n        rideBtn.setTextColor(if (riding) Ui.TEXT else 0xFFFFFFFF.toInt())')
rep('chip.text = if (riding) "Riding" else "Off"\n        chip.setTextColor(if (riding) Ui.GREEN_TEXT else Ui.DIM)',
    'chip.text = if (riding) "Riding" else "Off"\n        chip.setTextColor(if (riding) Ui.GREEN_TEXT else Ui.DIM)\n        chip.background = Ui.bg(if (riding) Ui.GREEN_SOFT else Ui.TONAL, 20, this)')
rep('UnitState.ARMED -> "Protected"', 'UnitState.ARMED -> "Protected"')
rep('else -> UnitState.name(s)', 'else -> UnitState.name(s)')
rep('"Release to send" else "Hold %.1f s".format((2000 - held) / 1000f)) else "Hold for SOS"', '"Release to send" else "Hold %.1f s".format((2000 - held) / 1000f)) else "Hold for SOS"')
rep('"Sensors ${"%.0f".format(StateBus.rateHz)} Hz to the unit · SMS sent ${StateBus.smsSent}, failed ${StateBus.smsFailed}"', '"Sensors ${"%.0f".format(StateBus.rateHz)} Hz to the unit · SMS sent ${StateBus.smsSent}, failed ${StateBus.smsFailed}"')
open(p, 'w', encoding='utf-8', newline='\n').write(s)
print('ok')
