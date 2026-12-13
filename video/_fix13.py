p = 'index.html'
s = open(p, encoding='utf-8').read()
def rep(a, b, count=None):
    global s
    assert a in s, a[:80]
    s = s.replace(a, b)

# laptop a little smaller so the right-hand column has a margin
rep("DM.lap = mk('div', 'abs', 'width:1498px;height:843px;", "DM.lap = mk('div', 'abs', 'width:1440px;height:810px;")
rep("transform-origin:0 0;transform:scale(.78)", "transform-origin:0 0;transform:scale(.75)")
s = s.replace("x: 1590, y: 126", "x: 1536, y: 126").replace("x: 1590, y: 292", "x: 1536, y: 292").replace("x: 1645, y: 636", "x: 1591, y: 636")
rep("DM.tilt = tile('dTilt', 'Tilt vs riding reference');", "DM.tilt = tile('dTilt', 'Tilt angle');")
rep("'Location and medical details to contacts'", "'Location and medical details'")

# phone picture-in-picture: the rider app's alarm screen, redrawn and driven by the unit's countdown
a = s.index("DM.pip = mk(")
b = s.index("\n", a)
pip = '''DM.pip = mk('div', 'abs', 'width:220px;height:440px;border-radius:30px;overflow:hidden;box-shadow:0 24px 60px rgba(15,23,42,.28),0 0 0 6px #15171c,0 0 0 7px #3a3f4a;background:linear-gradient(180deg,#fff1f2,#fff);text-align:center;color:#0f172a;font-family:Roboto,"Segoe UI",system-ui,sans-serif;text-transform:none', `<div style="margin:44px auto 0;width:max-content;font:600 8px Roboto,system-ui;letter-spacing:1.4px;color:#dc2626;background:#fee2e2;padding:3px 9px;border-radius:9px">EMERGENCY</div><div id="pTitle" style="font:700 17px Roboto,system-ui;margin-top:8px">Crash detected</div><div id="pRing" style="margin:14px auto 0;width:112px;height:112px;border-radius:50%;display:grid;place-items:center;background:conic-gradient(#dc2626 100%,#fee2e2 0)"><div id="pNum" style="width:96px;height:96px;border-radius:50%;background:#fff;display:grid;place-items:center;font:700 46px Roboto,system-ui">10</div></div><div id="pMsg" style="font:11px/1.35 Roboto,system-ui;color:#64748b;margin:12px 14px 0">Calling for help when this reaches 0. Tap I'm OK if you are fine.</div><div style="position:absolute;left:14px;right:14px;bottom:62px;height:56px;border-radius:14px;background:#16a34a;color:#fff;font:700 19px/56px Roboto,system-ui">I'm OK</div><div id="pHelp" style="position:absolute;left:14px;right:14px;bottom:20px;height:32px;border-radius:10px;border:1px solid #fca5a5;background:#fff;color:#dc2626;font:700 11px/30px Roboto,system-ui">Send help now</div>`);'''
s = s[:a] + pip + s[b:]
rep('<span class="tag" style="font-size:20px">Android app · emulator</span>', '<span class="tag" style="font-size:20px">RiderSOS phone app</span>')
rep("if (f && f.sos.otext)", """if (f && (f.sos.st === 2 || f.sos.st === 3)) {
    const c3 = f.sos.st === 3, frac3 = clamp(f.sos.rem / (f.sos.cd || 10));
    document.getElementById('pNum').textContent = c3 ? 'SOS' : Math.max(0, Math.ceil(f.sos.rem));
    document.getElementById('pNum').style.color = c3 ? '#dc2626' : '#0f172a'; document.getElementById('pNum').style.fontSize = c3 ? '30px' : '46px';
    document.getElementById('pRing').style.background = `conic-gradient(#dc2626 ${c3 ? 0 : (frac3 * 100).toFixed(1)}%,#fee2e2 0)`;
    document.getElementById('pTitle').textContent = c3 ? 'Help is being called' : 'Crash detected';
    document.getElementById('pMsg').textContent = c3 ? 'Your location and medical notes were sent to your emergency contacts.' : "Calling for help when this reaches 0. Tap I'm OK if you are fine.";
    document.getElementById('pHelp').style.visibility = c3 ? 'hidden' : 'visible';
  }
  if (f && f.sos.otext)""")
rep("Narration: synthesized voice ·", "Narration: synthesized voice · Phone screens redrawn from the app ·")
open(p, 'w', encoding='utf-8', newline='\n').write(s)
print('ok')
