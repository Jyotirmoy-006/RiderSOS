"""
One-off editor: rebuilds the Live tab of web/index.html around the 3D stage and a phone
mock-up (the rider app), and adds the import map. Run: python host/win/phone_ui.py
SPDX-License-Identifier: MIT
"""
import pathlib, re

p = pathlib.Path(__file__).resolve().parents[2] / "web" / "index.html"
h = p.read_text(encoding="utf-8")

# ---------------------------------------------------------------- import map
if '"importmap"' not in h:
    h = h.replace("<style>", '<script type="importmap">{"imports":{"three":"./three.module.min.js"}}</script>\n<style>', 1)

# ---------------------------------------------------------------- CSS
css = r"""
/* ---------- phone (rider app) ---------- */
.live{grid-template-columns:minmax(0,1fr) 392px !important;align-items:start}
.phone-wrap{position:sticky;top:14px;display:flex;flex-direction:column;align-items:center;gap:10px}
.phone{position:relative;width:378px;height:792px;border-radius:58px;padding:13px;
  background:linear-gradient(145deg,#3a3d42,#121316 40%,#2a2c30 70%,#0d0e10);
  box-shadow:0 0 0 1.5px #55595f,0 0 0 4px #0b0c0e,0 30px 60px rgba(0,0,0,.65),0 0 80px rgba(255,106,19,.08),inset 0 0 3px rgba(255,255,255,.4)}
.phone::before,.phone::after{content:"";position:absolute;background:linear-gradient(90deg,#2a2c30,#5a5e64,#2a2c30);border-radius:3px}
.phone::before{left:-4px;top:150px;width:5px;height:64px;box-shadow:0 84px 0 #3a3d42}
.phone::after{right:-4px;top:196px;width:5px;height:96px}
.screen{position:relative;width:100%;height:100%;border-radius:46px;overflow:hidden;background:#0b0c0f;color:#eef1f5;font:14px/1.35 "Segoe UI",system-ui,sans-serif}
.island{position:absolute;left:50%;top:11px;transform:translateX(-50%);width:118px;height:34px;border-radius:20px;background:#000;z-index:20;box-shadow:inset 0 0 0 1px #111}
.island::after{content:"";position:absolute;right:16px;top:11px;width:12px;height:12px;border-radius:50%;background:radial-gradient(circle at 35% 35%,#2b3b5a,#05070c 60%)}
.sbar{position:absolute;left:0;right:0;top:0;height:54px;display:flex;align-items:center;justify-content:space-between;padding:0 30px 0 34px;font:600 15px system-ui;z-index:19}
.sbar .ic{display:flex;gap:6px;align-items:center}
.app{position:absolute;inset:54px 0 0 0;overflow:hidden;display:flex;flex-direction:column}
.app-h{display:flex;align-items:center;gap:10px;padding:6px 18px 10px}
.app-h b{font:800 22px var(--disp);letter-spacing:1px}.app-h b span{color:var(--accent)}
.app-h .rs{margin-left:auto;font:700 11px var(--disp);letter-spacing:1.5px;padding:3px 9px;border-radius:99px;background:#16211c;color:var(--green)}
.app-h .rs.off{background:#221616;color:#ff8a80}
.pmap{position:relative;margin:0 12px;height:250px;border-radius:18px;overflow:hidden;background:#1c2230}
.pmap canvas{position:absolute;inset:0;width:100%;height:100%}
.pmap .att{position:absolute;right:8px;bottom:6px;font:10px system-ui;color:rgba(255,255,255,.55)}
.pmap .spd{position:absolute;left:10px;bottom:10px;width:58px;height:58px;border-radius:50%;background:rgba(10,12,16,.85);border:2px solid var(--accent);display:grid;place-items:center;text-align:center;font:800 22px/1 var(--disp)}
.pmap .spd small{display:block;font:700 9px var(--disp);letter-spacing:1px;color:var(--dim)}
.pcard{margin:10px 12px 0;padding:12px 14px;border-radius:16px;background:#14171d;border:1px solid #20242c}
.pcard .t{font:800 20px var(--disp);letter-spacing:1px}
.pcard .s{color:#aab2be;font-size:12.5px;margin-top:2px}
.pcard.ok .t{color:var(--green)}.pcard.warn .t{color:var(--amber)}.pcard.bad{background:#3a0e0b;border-color:#7a1d16}.pcard.bad .t{color:#fff}
.prow{display:grid;grid-template-columns:1fr 1fr 1fr;gap:6px;margin:10px 12px 0}
.prow div{background:#14171d;border:1px solid #20242c;border-radius:12px;padding:6px 8px;text-align:center}
.prow b{display:block;font:800 18px var(--disp)}.prow small{color:#8f97a4;font-size:10px;letter-spacing:.5px;text-transform:uppercase}
.pact{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin:10px 12px 0}
.pbtn{border:0;border-radius:14px;padding:12px 8px;font:800 15px var(--disp);letter-spacing:1px;cursor:pointer;color:#fff}
.pbtn.sos{background:linear-gradient(180deg,#e2372a,#a61b12)}.pbtn.ok{background:linear-gradient(180deg,#22a670,#137a50)}
.pbtn.ghost{background:#1b1f26;color:#dfe4ea;border:1px solid #2a2f38}
.ptest{margin:10px 12px 0;padding:10px 12px 12px;border-radius:16px;background:#101317;border:1px dashed #2c323c;flex:1;overflow:auto}
.ptest .lbl{font:800 11px var(--disp);letter-spacing:1.5px;color:#8f97a4;margin:2px 0 6px;text-transform:uppercase}
.ptest .chips{display:flex;flex-wrap:wrap;gap:6px;margin-bottom:6px}
.chipb{border:1px solid #2c323c;background:#181c22;color:#e7ebf0;border-radius:99px;padding:5px 10px;font:700 12px system-ui;cursor:pointer}
.chipb.c{border-color:#7a1d16;background:#2a0f0c;color:#ffb4ac}.chipb.s{border-color:#1d5a42;background:#0d2219;color:#a7f3d0}.chipb.a{border-color:#6b5310;background:#221a06;color:#ffd98a}
.homeb{position:absolute;left:50%;bottom:8px;transform:translateX(-50%);width:130px;height:5px;border-radius:3px;background:rgba(255,255,255,.55);z-index:30}
.alarm{position:absolute;inset:0;z-index:25;display:none;flex-direction:column;align-items:center;padding:86px 22px 30px;text-align:center;background:radial-gradient(circle at 50% 30%,#e0281c,#8c0f08 70%)}
.alarm.on{display:flex}
.alarm .h{font:800 30px var(--disp);letter-spacing:2px}
.alarm .r{margin:22px 0 12px;width:190px;height:190px;border-radius:50%;display:grid;place-items:center;background:conic-gradient(#fff calc(var(--p)*1%),rgba(255,255,255,.18) 0)}
.alarm .r b{width:166px;height:166px;border-radius:50%;background:#7a0b06;display:grid;place-items:center;font:800 84px var(--disp)}
.alarm .m{font-size:14px;color:#ffe0dc;min-height:40px}
.alarm .okb{margin-top:auto;width:100%;height:120px;border-radius:24px;border:0;background:#0d0f12;color:#fff;font:800 40px var(--disp);letter-spacing:2px;cursor:pointer;box-shadow:0 10px 30px rgba(0,0,0,.4)}
.alarm .hb{margin-top:10px;width:100%;border-radius:16px;border:2px solid rgba(255,255,255,.6);background:transparent;color:#fff;font:800 18px var(--disp);letter-spacing:1px;padding:12px;cursor:pointer}
.notif{position:absolute;left:10px;right:10px;top:52px;z-index:28;border-radius:20px;padding:10px 12px;background:rgba(32,34,40,.96);backdrop-filter:blur(10px);box-shadow:0 10px 30px rgba(0,0,0,.5);display:none;gap:10px;align-items:flex-start;font-size:12.5px}
.notif.on{display:flex}
.notif .ico{flex:none;width:34px;height:34px;border-radius:9px;background:#2bd576;display:grid;place-items:center;color:#062}
.notif b{font-size:13px}
.below{display:grid;grid-template-columns:1fr 1fr;gap:14px;margin-top:14px}
@media(max-width:1150px){.below{grid-template-columns:1fr}}
"""
h = h.replace("</style>", css + "</style>", 1)

# ---------------------------------------------------------------- Live tab markup
live = r"""<!-- ============================================================ LIVE -->
<section class="tab on" id="t-live">
 <div class="live">
  <div>
   <div class="stage" id="stage">
     <canvas id="scene"></canvas>
     <div class="hud">
       <div class="tl"><span class="chip s6" id="hud-state"><i></i><span>OFFLINE</span></span><span class="chip small" id="hud-src">-</span></div>
       <div class="note3d" id="hud-note">3D replay of the unit's telemetry<br>scenario course &middot; dusk</div>
       <div class="cd" id="hud-cd"><div class="ring" id="hud-ring" style="--p:100"><b id="hud-sec">15</b></div><div class="t">CRASH DETECTED</div><div class="s">Calling for help unless the rider taps I'M OK</div></div>
       <div class="dash">
         <div><canvas id="g-lean"></canvas></div>
         <div class="spd"><div class="v" id="hud-kmh">0</div><div class="u">KM/H</div><div class="g" id="hud-gps">GNSS -</div></div>
         <div class="rgt">
           <div class="cell">lean<b id="hud-lean">0&deg;</b></div><div class="cell">g<b id="hud-g">1.00</b></div>
           <div class="cell" style="grid-column:span 2">impact<canvas id="g-imp"></canvas></div>
           <div class="cell" style="display:none">tilt<b id="hud-tilt">0</b></div>
         </div>
       </div>
       <div class="wait" id="hud-wait">Waiting for sensors &middot; start a ride on the phone or pick a test ride</div>
     </div>
   </div>
   <div class="tele">
     <div class="panel"><h2>Detector <span class="tag t-dim" id="m-axes">axes -</span></h2><div class="steps" id="steps"><span>CALIB</span><span>RIDING</span><span>CHECK</span><span>DOWN</span></div><div class="note" id="m-det">-</div><canvas id="chart" style="margin-top:6px"></canvas></div>
     <div class="panel"><h2>Attitude</h2><div class="row"><div class="metric"><span class="lbl">tilt vs riding</span><span><span class="big-num" id="m-tilt">-</span><span class="unit">deg</span></span></div><div class="metric"><span class="lbl">GNSS speed</span><span><span class="big-num" id="m-kmh">-</span><span class="unit">km/h</span></span></div></div><div class="note" id="lean-src">-</div></div>
     <div class="panel"><h2>Impact</h2><div class="row"><div class="metric"><span class="lbl">now</span><span class="big-num" id="m-a">-</span></div><div class="metric"><span class="lbl">peak 10 s</span><span class="big-num" id="m-peak">-</span></div></div><div class="note">trigger at 4 g &middot; free fall &middot; fast roll &middot; sustained tilt</div></div>
   </div>
   <div class="below">
     <div class="situ off" id="state">
       <div class="big" id="st-big">OFFLINE</div>
       <div class="head" id="st-head">Waiting for the unit ...</div>
       <div class="cdbar" id="cdbar"><i id="cdfill"></i></div>
       <div class="meta" id="st-meta"></div>
       <div class="btns" style="margin-top:12px" id="st-btns"></div>
       <div class="btns" style="margin-top:12px">
         <button class="btn" onclick="cmd('resolve')">Desk: close</button>
         <button class="btn" onclick="cmd('stop')">Stop test ride</button>
         <select id="cd" onchange="cmd('countdown '+this.value)"><option value="10">10 s window</option><option value="15" selected>15 s window</option><option value="20">20 s window</option><option value="30">30 s window</option></select>
       </div>
     </div>
     <div class="panel">
       <h2>Message to emergency contacts</h2>
       <div class="sms empty" id="out">No message yet.</div>
       <div class="note" id="out-st"></div>
       <div class="kv" style="margin-top:10px">
         <b>rider</b><span><span id="r-name">-</span> &middot; blood <span id="r-blood">-</span></span>
         <b>contacts</b><span id="r-contacts" class="mono">-</span>
         <b>sensor head</b><span id="r-dev">-</span>
         <b>location</b><span id="r-loc">-</span>
       </div>
     </div>
   </div>
   <div class="panel" style="margin-top:14px"><h2>Unit log</h2><div class="ev" id="ev"></div></div>
  </div>

  <div class="phone-wrap">
   <div class="phone"><div class="screen">
     <div class="island"></div>
     <div class="sbar"><span id="ph-time">9:41</span><span class="ic">
       <svg width="18" height="12" viewBox="0 0 18 12"><rect x="0" y="8" width="3" height="4" rx="1" fill="#fff"/><rect x="5" y="5" width="3" height="7" rx="1" fill="#fff"/><rect x="10" y="2.5" width="3" height="9.5" rx="1" fill="#fff"/><rect x="15" y="0" width="3" height="12" rx="1" fill="#fff"/></svg>
       <b style="font-size:12px">5G</b>
       <svg width="27" height="13" viewBox="0 0 27 13"><rect x=".5" y=".5" width="23" height="12" rx="3.5" fill="none" stroke="rgba(255,255,255,.5)"/><rect x="2" y="2" width="17" height="9" rx="2" fill="#fff"/><rect x="25" y="4" width="2" height="5" rx="1" fill="rgba(255,255,255,.5)"/></svg></span></div>
     <div class="notif" id="ph-notif"><div class="ico">&#9993;</div><div><b>Messages &middot; now</b><div id="ph-notif-t">-</div></div></div>
     <div class="app">
       <div class="app-h"><svg width="26" height="26" viewBox="0 0 108 108"><path fill="#FF3B30" d="M54,16 L84,27 L84,52 C84,72 71,86 54,93 C37,86 24,72 24,52 L24,27 Z"/><path fill="#fff" d="M48,34h12v14h14v12h-14v14h-12v-14h-14v-12h14z"/></svg><b>Rider<span>SOS</span></b><span class="rs off" id="ph-rs">NOT RIDING</span></div>
       <div class="pmap"><canvas id="map"></canvas><div class="spd"><div><span id="ph-kmh">0</span><small>KM/H</small></div></div><div class="att" id="map-tag">-</div></div>
       <div class="pcard" id="ph-card"><div class="t" id="ph-t">Not connected</div><div class="s" id="ph-s">Start a ride or pick a test ride below.</div></div>
       <div class="prow"><div><b id="ph-lean">0&deg;</b><small>lean</small></div><div><b id="ph-g">1.0</b><small>g</small></div><div><b id="ph-gps">-</b><small>GNSS</small></div></div>
       <div class="pact"><button class="pbtn ok" onclick="cmd('cancel')">I'M OK</button><button class="pbtn sos" id="ph-sos">HOLD FOR SOS</button></div>
       <div class="ptest"><div id="scn"></div></div>
     </div>
     <div class="alarm" id="ph-alarm">
       <div class="h" id="ph-ah">CRASH DETECTED</div>
       <div class="r" id="ph-ar" style="--p:100"><b id="ph-as">15</b></div>
       <div class="m" id="ph-am">Calling for help when this reaches 0.<br>Tap I'M OK if you are fine.</div>
       <button class="okb" onclick="cmd('cancel')">I'M OK</button>
       <button class="hb" id="ph-hb" onclick="cmd('sos')">Send help now</button>
     </div>
     <div class="homeb"></div>
   </div></div>
   <div class="note" style="text-align:center;max-width:380px">The rider's phone: in the prototype it is also the unit's sensor head and SMS modem. Test rides stream through the same link the phone uses.</div>
  </div>
 </div>
</section>

"""
s = h.index("<!-- ============================================================ LIVE -->")
e = h.index("<!-- ============================================================ PROOF -->")
h = h[:s] + live + h[e:]
p.write_text(h, encoding="utf-8", newline="\n")
print("ok", len(h))
