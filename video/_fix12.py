import re
p = '../web/index.html'
s = open(p, encoding='utf-8').read()
def rep(a, b):
    global s
    assert a in s, a[:80]
    s = s.replace(a, b)

# ---- CSS block for the phone: light, calm, same look as the Android app
a = s.index("/* ---------- phone (rider app) ---------- */")
b = s.index(".below{display:grid")
css = r'''/* ---------- phone (rider app) ---------- */
.live{grid-template-columns:minmax(0,1fr) 392px !important;align-items:start}
.phone-wrap{position:sticky;top:14px;display:flex;flex-direction:column;align-items:center;gap:10px}
.phone{position:relative;width:378px;height:792px;border-radius:58px;padding:13px;
  background:linear-gradient(145deg,#3a3d42,#121316 40%,#2a2c30 70%,#0d0e10);
  box-shadow:0 0 0 1.5px #55595f,0 0 0 4px #0b0c0e,0 30px 60px rgba(0,0,0,.65),0 0 80px rgba(255,106,19,.08),inset 0 0 3px rgba(255,255,255,.4)}
.phone::before,.phone::after{content:"";position:absolute;background:linear-gradient(90deg,#2a2c30,#5a5e64,#2a2c30);border-radius:3px}
.phone::before{left:-4px;top:150px;width:5px;height:64px;box-shadow:0 84px 0 #3a3d42}
.phone::after{right:-4px;top:196px;width:5px;height:96px}
.screen{position:relative;width:100%;height:100%;border-radius:46px;overflow:hidden;background:#f3f5f9;color:#0f172a;font:14px/1.35 Roboto,"Segoe UI",system-ui,sans-serif}
.island{position:absolute;left:50%;top:11px;transform:translateX(-50%);width:118px;height:34px;border-radius:20px;background:#000;z-index:20;box-shadow:inset 0 0 0 1px #111}
.island::after{content:"";position:absolute;right:16px;top:11px;width:12px;height:12px;border-radius:50%;background:radial-gradient(circle at 35% 35%,#2b3b5a,#05070c 60%)}
.sbar{position:absolute;left:0;right:0;top:0;height:54px;display:flex;align-items:center;justify-content:space-between;padding:0 30px 0 34px;font:600 15px system-ui;z-index:19;color:#0f172a}
.sbar .ic{display:flex;gap:6px;align-items:center}
.app{position:absolute;inset:54px 0 0 0;overflow:hidden;display:flex;flex-direction:column}
.app-h{display:flex;align-items:center;gap:10px;padding:6px 18px 10px}
.app-h b{font:700 22px Roboto,system-ui,sans-serif;letter-spacing:0;color:#0f172a}.app-h b span{color:inherit}
.app-h .rs{margin-left:auto;font:600 13px Roboto,system-ui,sans-serif;padding:5px 13px;border-radius:99px;background:#dcfce7;color:#15803d;text-transform:lowercase;display:inline-block}
.app-h .rs::first-letter{text-transform:uppercase}
.app-h .rs.off{background:#e8eef8;color:#64748b}
.pmap{position:relative;margin:0 12px;height:250px;border-radius:20px;overflow:hidden;background:#e6ecf4}
.pmap canvas{position:absolute;inset:0;width:100%;height:100%}
.pmap .att{position:absolute;right:8px;bottom:6px;font:10px system-ui;color:rgba(15,23,42,.45)}
.pmap .spd{position:absolute;left:10px;bottom:10px;width:58px;height:58px;border-radius:50%;background:#fff;border:2.5px solid #2563eb;display:grid;place-items:center;text-align:center;font:700 22px/1 Roboto,system-ui,sans-serif;color:#0f172a;box-shadow:0 2px 8px rgba(15,23,42,.18)}
.pmap .spd small{display:block;font:600 9px Roboto,system-ui;letter-spacing:.6px;color:#64748b}
.pcard{margin:10px 12px 0;padding:14px 16px;border-radius:20px;background:#fff;border:1px solid #e2e8f0;box-shadow:0 2px 8px rgba(15,23,42,.06)}
.pcard .t{font:700 24px Roboto,system-ui,sans-serif;color:#64748b}
.pcard .s{color:#64748b;font-size:13px;margin-top:2px}
.pcard.ok .t{color:#15803d}.pcard.warn .t{color:#b45309}.pcard.bad{background:#fff1f2;border-color:#fecaca}.pcard.bad .t{color:#dc2626}
.prow{display:grid;grid-template-columns:1fr 1fr 1fr;gap:8px;margin:10px 12px 0}
.prow div{background:#fff;border:1px solid #e2e8f0;border-radius:16px;padding:8px 8px;text-align:center;box-shadow:0 2px 8px rgba(15,23,42,.06)}
.prow b{display:block;font:700 20px Roboto,system-ui,sans-serif;color:#0f172a}.prow small{color:#64748b;font-size:10px;letter-spacing:.8px;text-transform:uppercase}
.pact{display:grid;grid-template-columns:1fr 1fr;gap:10px;margin:12px 12px 0}
.pbtn{border:0;border-radius:16px;padding:14px 8px;font:700 16px Roboto,system-ui,sans-serif;letter-spacing:0;cursor:pointer;color:#fff}
.pbtn.sos{background:#dc2626}.pbtn.ok{background:#16a34a}
.pbtn.ghost{background:#e8eef8;color:#0f172a}
.ptest{margin:12px 12px 26px;padding:10px 12px 12px;border-radius:16px;background:#fff;border:1px dashed #cbd5e1;flex:1;overflow:auto}
.ptest .lbl{font:600 11px Roboto,system-ui,sans-serif;letter-spacing:1px;color:#64748b;margin:2px 0 6px;text-transform:uppercase}
.ptest .chips{display:flex;flex-wrap:wrap;gap:6px;margin-bottom:6px}
.chipb{border:1px solid #e2e8f0;background:#f1f5f9;color:#0f172a;border-radius:99px;padding:5px 10px;font:600 12px Roboto,system-ui;cursor:pointer}
.chipb.c{border-color:#fecaca;background:#fee2e2;color:#b91c1c}.chipb.s{border-color:#bbf7d0;background:#dcfce7;color:#15803d}.chipb.a{border-color:#fde68a;background:#fef3c7;color:#b45309}
.homeb{position:absolute;left:50%;bottom:8px;transform:translateX(-50%);width:130px;height:5px;border-radius:3px;background:rgba(15,23,42,.35);z-index:30}
.alarm{position:absolute;inset:0;z-index:25;display:none;flex-direction:column;align-items:center;padding:86px 22px 30px;text-align:center;background:linear-gradient(180deg,#fff1f2,#fff);color:#0f172a}
.alarm.on{display:flex}
.alarm .h{font:700 28px Roboto,system-ui,sans-serif;letter-spacing:0;color:#0f172a}
.alarm .h::before{content:"EMERGENCY";display:block;margin:0 auto 12px;width:max-content;font:600 11px Roboto,system-ui;letter-spacing:1.6px;color:#dc2626;background:#fee2e2;padding:5px 14px;border-radius:99px}
.alarm .r{margin:22px 0 12px;width:196px;height:196px;border-radius:50%;display:grid;place-items:center;background:conic-gradient(#dc2626 calc(var(--p)*1%),#fee2e2 0);box-shadow:0 10px 30px rgba(185,28,28,.15)}
.alarm .r b{width:168px;height:168px;border-radius:50%;background:#fff;color:#0f172a;display:grid;place-items:center;font:700 84px Roboto,system-ui,sans-serif}
.alarm .m{font-size:14px;color:#64748b;min-height:40px}
.alarm .okb{margin-top:auto;width:100%;height:112px;border-radius:24px;border:0;background:#16a34a;color:#fff;font:700 32px Roboto,system-ui,sans-serif;letter-spacing:0;cursor:pointer}
.alarm .hb{margin-top:10px;width:100%;border-radius:16px;border:1.5px solid #fca5a5;background:#fff;color:#dc2626;font:700 17px Roboto,system-ui,sans-serif;letter-spacing:0;padding:14px;cursor:pointer}
.notif{position:absolute;left:10px;right:10px;top:52px;z-index:28;border-radius:20px;padding:10px 12px;background:rgba(255,255,255,.97);color:#0f172a;box-shadow:0 10px 30px rgba(15,23,42,.22);display:none;gap:10px;align-items:flex-start;font-size:12.5px}
.notif.on{display:flex}
.notif .ico{flex:none;width:34px;height:34px;border-radius:9px;background:#2563eb;display:grid;place-items:center;color:#fff}
.notif b{font-size:13px}
'''
s = s[:a] + css + s[b:]

# ---- status bar icons: dark on light
a = s.index('<div class="sbar">'); b = s.index('<div class="notif"')
seg = s[a:b].replace('fill="#fff"', 'fill="#0f172a"').replace('rgba(255,255,255,.5)', 'rgba(15,23,42,.4)')
s = s[:a] + seg + s[b:]

# ---- mixed-case labels
rep('id="ph-rs">NOT RIDING</span>', 'id="ph-rs">Not riding</span>')
rep("<button class=\"pbtn ok\" onclick=\"cmd('cancel')\">I'M OK</button><button class=\"pbtn sos\" id=\"ph-sos\">HOLD FOR SOS</button>", "<button class=\"pbtn ok\" onclick=\"cmd('cancel')\">I'm OK</button><button class=\"pbtn sos\" id=\"ph-sos\">Hold for SOS</button>")
rep('<div class="h" id="ph-ah">CRASH DETECTED</div>', '<div class="h" id="ph-ah">Crash detected</div>')
rep("Tap I'M OK if you are fine.</div>\n       <button class=\"okb\" onclick=\"cmd('cancel')\">I'M OK</button>", "Tap I'm OK if you are fine.</div>\n       <button class=\"okb\" onclick=\"cmd('cancel')\">I'm OK</button>")
rep("F.link.src === 2 ? 'TEST RIDE' : 'RIDING') : 'NOT RIDING'", "F.link.src === 2 ? 'Test ride' : 'Riding') : 'Not riding'")
rep("$('ph-ah').textContent = 'CRASH DETECTED';", "$('ph-ah').textContent = 'Crash detected';")
rep("Tap I\\'M OK if you are fine.", "Tap I\\'m OK if you are fine.")
rep("$('ph-ah').textContent = 'HELP IS BEING CALLED';", "$('ph-ah').textContent = 'Help is being called';")
rep("(s.st === 0 ? 'Protected' : ST[s.st])", "['Protected', 'Checking', 'Crash detected', 'Help dispatched', 'Resolved', 'Bike down (parked)', 'Offline'][s.st]")

# ---- map colours
rep("x.fillStyle = '#1f2430'; x.fillRect(0, 0, W, H);", "x.fillStyle = '#e6ecf4'; x.fillRect(0, 0, W, H);")
rep("x.fillStyle = '#8a94a3'; x.font = '12px system-ui'; x.fillText('map loading ...'", "x.fillStyle = '#64748b'; x.font = '12px system-ui'; x.fillText('map loading ...'")
rep("x.fillStyle = rnd() < .18 ? '#1f3326' : '#2a303d';", "x.fillStyle = rnd() < .18 ? '#cfe8d5' : '#f9fbfd';")
rep("line(7.5 * sc + 4, '#151820'); line(7 * sc, '#59606e'); line(1, 'rgba(255,255,255,.25)');", "line(7.5 * sc + 4, '#cdd6e3'); line(7 * sc, '#ffffff'); line(1, 'rgba(100,116,139,.35)');")
rep("x.strokeStyle = '#3d8bff'; x.lineWidth = 5;", "x.strokeStyle = '#2563eb'; x.lineWidth = 5;")
rep("x.fillStyle = 'rgba(61,139,255,.25)'; x.beginPath(); x.arc(cx, cy, 16, 0, 7); x.fill();", "x.fillStyle = 'rgba(37,99,235,.22)'; x.beginPath(); x.arc(cx, cy, 16, 0, 7); x.fill();")
rep("x.fillStyle = '#3d8bff'; x.beginPath(); x.moveTo(cx, cy - 7);", "x.fillStyle = '#2563eb'; x.beginPath(); x.moveTo(cx, cy - 7);")
rep("x.fillStyle = 'rgba(10,12,16,.8)'; x.beginPath(); x.arc(0, 0, 13, 0, 7); x.fill();", "x.fillStyle = '#ffffff'; x.beginPath(); x.arc(0, 0, 13, 0, 7); x.fill();")
rep("x.fillStyle = '#cfd5de'; x.beginPath(); x.moveTo(0, 10);", "x.fillStyle = '#94a3b8'; x.beginPath(); x.moveTo(0, 10);")
open(p, 'w', encoding='utf-8', newline='\n').write(s)
print('ok')
