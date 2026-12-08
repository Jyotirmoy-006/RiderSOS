"""
One-off editor for web/index.html script: phone app behaviour, map from the 3D world,
course + sensor clock to the 3D scene. Run: python host/win/phone_js.py
SPDX-License-Identifier: MIT
"""
import pathlib, re

p = pathlib.Path(__file__).resolve().parents[2] / "web" / "index.html"
h = p.read_text(encoding="utf-8")

def rep(old, new, count=1):
    global h
    if old not in h:
        raise SystemExit("not found: " + old[:80])
    h = h.replace(old, new, count)

# scenario chips for the phone
rep("$('scn').innerHTML = Object.entries(SCN).map(([g, l]) => `<div class=\"scn-g\"><div class=\"lbl\">${g}</div><div class=\"btns\">${l.map(s => `<button class=\"btn ${s[2]}\" onclick=\"cmd('inject ${s[0]}')\">${s[1]}</button>`).join('')}</div></div>`).join('');",
    "$('scn').innerHTML = Object.entries(SCN).map(([g, l]) => `<div class=\"lbl\">Test ride &middot; ${g}</div><div class=\"chips\">${l.map(s => `<button class=\"chipb ${s[2] === 'red' ? 'c' : s[2] === 'green' ? 's' : s[2] === 'amber' ? 'a' : ''}\" onclick=\"cmd('inject ${s[0]}')\">${s[1]}</button>`).join('')}</div>`).join('');\n"
    "(function holdSos() {\n"
    "  const b = $('ph-sos'); let t0 = 0, timer = null;\n"
    "  const down = () => { t0 = Date.now(); b.textContent = 'HOLD ...'; timer = setTimeout(() => { cmd('sos'); b.textContent = 'SOS SENT'; }, 2000); };\n"
    "  const up = () => { clearTimeout(timer); setTimeout(() => b.textContent = 'HOLD FOR SOS', 1200); };\n"
    "  b.addEventListener('pointerdown', down); b.addEventListener('pointerup', up); b.addEventListener('pointerleave', up);\n"
    "})();")

# map: drawn from the same road the 3D scene built
s = h.index("/* ---------------------------------------------------------------- GNSS mini map */")
e = h.index("/* ================================================================ the ride scene")
h = h[:s] + r"""/* ---------------------------------------------------------------- phone map (same road as the 3D scene) */
const mapTrail = [];
function drawMap(f) {
  const g = fit($('map')); if (!g) return; const {x, W, H} = g;
  const wi = window.RS3D && window.RS3D.worldInfo(), bp = window.RS3D && window.RS3D.bikePose();
  x.fillStyle = '#1f2430'; x.fillRect(0, 0, W, H);
  if (!wi || !bp) { x.fillStyle = '#8a94a3'; x.font = '12px system-ui'; x.fillText('map loading ...', 12, 20); return; }
  const sc = 1.25, cx = W / 2, cy = H * 0.62, rot = bp.psi;            // heading-up, like a navigation app
  const P = (px, pz) => { const dx = px - bp.x, dz = pz - bp.z; const c = Math.cos(rot), s = Math.sin(rot);
    return [cx + (dx * c - dz * s) * sc, cy + (dx * s + dz * c) * sc]; };
  // blocks and parks on a grid, kept off the road
  x.save();
  let seed = 3; const rnd = () => (seed = (seed * 16807) % 2147483647) / 2147483647;
  const road = wi.road;
  const near = (px, pz, r) => { for (let i = 0; i < road.length; i += 3) if (Math.hypot(road[i].x - px, road[i].z - pz) < r) return true; return false; };
  const gx = Math.floor(bp.x / 40), gz = Math.floor(bp.z / 40);
  for (let i = -6; i <= 6; i++) for (let j = -6; j <= 6; j++) {
    seed = ((gx + i) * 7919 + (gz + j) * 104729) >>> 0 || 1; rnd();
    const px = (gx + i) * 40 + 20, pz = (gz + j) * 40 + 20;
    if (near(px, pz, 26)) continue;
    const [a, b] = P(px, pz); if (a < -40 || a > W + 40 || b < -40 || b > H + 40) continue;
    x.save(); x.translate(a, b); x.rotate(rot);
    x.fillStyle = rnd() < .18 ? '#1f3326' : '#2a303d'; x.fillRect(-14 * sc, -14 * sc, 28 * sc, 28 * sc); x.restore();
  }
  // road casing + road
  const line = (w, col) => { x.strokeStyle = col; x.lineWidth = w; x.lineJoin = 'round'; x.lineCap = 'round'; x.beginPath();
    road.forEach((p, i) => { const [a, b] = P(p.x, p.z); i ? x.lineTo(a, b) : x.moveTo(a, b); }); x.stroke(); };
  line(7.5 * sc + 4, '#151820'); line(7 * sc, '#59606e'); line(1, 'rgba(255,255,255,.25)');
  // the route ridden so far
  if (!mapTrail.length || Math.hypot(bp.x - mapTrail[mapTrail.length - 1][0], bp.z - mapTrail[mapTrail.length - 1][1]) > 1.5) { mapTrail.push([bp.x, bp.z]); if (mapTrail.length > 900) mapTrail.shift(); }
  const lastJump = mapTrail.length > 1 && Math.hypot(mapTrail[mapTrail.length - 1][0] - mapTrail[mapTrail.length - 2][0], mapTrail[mapTrail.length - 1][1] - mapTrail[mapTrail.length - 2][1]) > 60;
  if (lastJump) mapTrail.splice(0, mapTrail.length - 1);
  x.strokeStyle = '#3d8bff'; x.lineWidth = 5; x.beginPath();
  mapTrail.forEach((p, i) => { const [a, b] = P(p[0], p[1]); i ? x.lineTo(a, b) : x.moveTo(a, b); }); x.stroke();
  x.restore();
  // crash pin
  const inc = f.inc[0];
  if (inc && f.sos.st >= 2 && f.sos.st <= 4) {
    const t = Date.now() / 300;
    x.strokeStyle = 'rgba(239,59,45,.7)'; x.lineWidth = 2; x.beginPath(); x.arc(cx, cy, 10 + (t % 3) * 6, 0, 7); x.stroke();
  }
  // position puck
  x.fillStyle = 'rgba(61,139,255,.25)'; x.beginPath(); x.arc(cx, cy, 16, 0, 7); x.fill();
  x.fillStyle = '#fff'; x.beginPath(); x.arc(cx, cy, 8.5, 0, 7); x.fill();
  x.fillStyle = '#3d8bff'; x.beginPath(); x.moveTo(cx, cy - 7); x.lineTo(cx + 5.5, cy + 5); x.lineTo(cx, cy + 2); x.lineTo(cx - 5.5, cy + 5); x.closePath(); x.fill();
  // compass
  x.save(); x.translate(W - 22, 22); x.rotate(rot);
  x.fillStyle = 'rgba(10,12,16,.8)'; x.beginPath(); x.arc(0, 0, 13, 0, 7); x.fill();
  x.fillStyle = '#ef3b2d'; x.beginPath(); x.moveTo(0, -10); x.lineTo(4, 0); x.lineTo(-4, 0); x.fill();
  x.fillStyle = '#cfd5de'; x.beginPath(); x.moveTo(0, 10); x.lineTo(4, 0); x.lineTo(-4, 0); x.fill();
  x.restore();
}

""" + h[e:]

# sceneFrame: course + sensor clock
rep("  tgt = {lean, pitch: d.pitch || 0, kmh: kmh || 0, down, det: d.st, sos: f.sos.st, link: f.link.c, tilt: d.tilt,",
    "  tgt = {lean, pitch: d.pitch || 0, kmh: kmh || 0, down, det: d.st, sos: f.sos.st, link: f.link.c, tilt: d.tilt, st: f.st, course: f.link.src === 2 ? f.course : 0,")
rep("if (!down && (f.sos.st === 2 || f.sos.st === 3) && d.st !== 1 && tgt.down) { tgt = Object.assign({}, tgt, {kmh: 0, sos: f.sos.st});",
    "if (!down && (f.sos.st === 2 || f.sos.st === 3) && d.st !== 1 && tgt.down) { tgt = Object.assign({}, tgt, {kmh: 0, sos: f.sos.st, link: false});")

# phone state in the HUD update
rep("  $('hud-wait').style.display = F.link.c || s.st === 2 || s.st === 3 ? 'none' : 'grid';",
    r"""  $('hud-wait').style.display = F.link.c || s.st === 2 || s.st === 3 ? 'none' : 'grid';
  // ---- phone
  const d = new Date(); $('ph-time').textContent = d.getHours() + ':' + String(d.getMinutes()).padStart(2, '0');
  const rs = $('ph-rs'); rs.textContent = F.link.c ? (F.link.src === 2 ? 'TEST RIDE' : 'RIDING') : 'NOT RIDING'; rs.className = 'rs' + (F.link.c ? '' : ' off');
  const card = $('ph-card');
  const st2 = s.st === 2 || s.st === 3;
  card.className = 'pcard ' + (st2 ? 'bad' : s.st === 1 || s.st === 5 ? 'warn' : F.link.c ? 'ok' : '');
  $('ph-t').textContent = F.link.c || st2 ? (s.st === 0 ? 'Protected' : ST[s.st]) : 'Not connected';
  $('ph-s').textContent = F.link.c || st2 ? s.head : 'Start a ride or pick a test ride below.';
  $('ph-kmh').textContent = Math.round(hs.v);
  $('ph-lean').textContent = `${Math.abs(l).toFixed(0)}°${Math.abs(l) < 2 ? '' : l > 0 ? 'L' : 'R'}`;
  $('ph-g').textContent = fmt(Math.max(F.amax || 0, F.det.a), 1);
  $('ph-gps').textContent = F.gps.fix ? `±${fmt(F.gps.acc)}m` : 'no fix';
  $('map-tag').textContent = 'RiderSOS map · heading up';
  const al = $('ph-alarm'); al.classList.toggle('on', st2);
  if (s.st === 2) { $('ph-ah').textContent = 'CRASH DETECTED'; $('ph-as').textContent = Math.ceil(s.rem); $('ph-ar').style.setProperty('--p', 100 * s.rem / s.cd);
    $('ph-am').innerHTML = 'Calling for help when this reaches 0.<br>Tap I\'M OK if you are fine.'; $('ph-hb').style.display = ''; }
  if (s.st === 3) { $('ph-ah').textContent = 'HELP IS BEING CALLED'; $('ph-as').textContent = 'SOS'; $('ph-ar').style.setProperty('--p', 100);
    $('ph-am').textContent = 'Your location, crash type and medical notes were sent to your emergency contacts.'; $('ph-hb').style.display = 'none'; }
  const nt = $('ph-notif');
  if (s.oseq && s.oseq !== hs.lastSms) { hs.lastSms = s.oseq; hs.notifUntil = Date.now() + 6000; $('ph-notif-t').textContent = s.otext.slice(0, 140) + (s.otext.length > 140 ? '…' : ''); }
  nt.classList.toggle('on', Date.now() < (hs.notifUntil || 0));""")

# module init: course URL for the recorded demo
rep("try { RS3D.init(document.getElementById('scene')); window.RS3D = RS3D; }",
    "const demo = !!window.RIDERSOS_DEMO || new URLSearchParams(location.search).has('demo');\ntry { RS3D.init(document.getElementById('scene'), {courseUrl: demo ? 'demo/course.json' : 'course.json'}); window.RS3D = RS3D; }")

# draw the map at animation rate (it follows the 3D bike), not only on telemetry frames
rep("  hudUpdate();\n  gaugeLean(hs.lean, tgt.down);", "  hudUpdate();\n  if (F) drawMap(F);\n  gaugeLean(hs.lean, tgt.down);")
rep("  drawMap(f);\n\n  // message", "\n  // message")
p.write_text(h, encoding="utf-8", newline="\n")
print("ok")
