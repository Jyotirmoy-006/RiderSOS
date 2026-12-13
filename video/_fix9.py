import re
p = 'index.html'
s = open(p, encoding='utf-8').read()

def rep(a, b, n=None):
    global s
    assert a in s, a[:70]
    s = s.replace(a, b)

# ---- CSS: bright, clean
rep("html,body{margin:0;background:#000;overflow:hidden}", "html,body{margin:0;background:#fff;overflow:hidden}*{text-shadow:none !important}")
rep("background:#05060a;font-family", "background:#f5f8fc;font-family")
s = re.sub(r"\.card\{background:[^\n]*?\}\n", ".card{background:#fff;border:1px solid #e2e8f0;border-radius:22px;box-shadow:0 18px 50px rgba(15,23,42,.10),0 2px 6px rgba(15,23,42,.05)}\n", s, count=1)
s = re.sub(r"background:rgba\(0,0,0,\.45\)\}", "background:rgba(255,255,255,.9)}", s, count=1)
s = re.sub(r"#vig\{[^\n]*?\}\n", "#vig{display:none}\n", s, count=1)
s = re.sub(r"opacity:\.17;pointer-events:none\}", "opacity:0;pointer-events:none}", s, count=1)

# ---- palette: dark text on light, deeper accents
for a, b in [("#34d399", "#059669"), ("#fbbf24", "#d97706"), ("#22d3ee", "#0891b2"), ("#ff9a3c", "#ea580c"),
             ("#c8ced8", "#334155"), ("#e6eaf0", "#0f172a"), ("#f1f3f6", "#0f172a"), ("#8f97a4", "#64748b"),
             ("#6d7685", "#64748b"), ("#5d6572", "#94a3b8"), ("#7d8696", "#64748b"), ("#cfe9dc", "#064e3b"),
             ("#ffe08a", "#92400e"), ("#6b5a1d", "#f59e0b"), ("#e8c36a", "#b45309"), ("#1d222b", "#e2e8f0"),
             ("#3b414d", "#cbd5e1"), ("#3a404c", "#cbd5e1"), ("#4b5362", "#94a3b8"), ("#232831", "#e2e8f0"),
             ("#566070", "#94a3b8"), ("#242a33", "#e2e8f0"),
             ("0 36px 90px rgba(0,0,0,.6)", "0 24px 60px rgba(15,23,42,.14)")]:
    s = s.replace(a, b)
s = re.sub(r"(borderColor = [^;]*?)'#2b303a'", r"\1'#e2e8f0'", s)
s = s.replace("'#9aa4b2'", "'#475569'")

# ---- gauge, helmet, title letters, countdown number
s = s.replace("stroke: '#1f7a55'", "stroke: '#34d399'").replace("stroke: '#9a7a14'", "stroke: '#fbbf24'").replace("stroke: '#9a2a22'", "stroke: '#f87171'")
s = s.replace("x2: 260, y2: 70, stroke: '#fff'", "x2: 260, y2: 70, stroke: '#0f172a'").replace("cx: 260, cy: 270, r: 14, fill: '#fff'", "cx: 260, cy: 270, r: 14, fill: '#0f172a'")
s = s.replace("r: 18, fill: '#f4f6f8' }", "r: 18, fill: '#ffffff', stroke: '#94a3b8', 'stroke-width': 2 }")
s = s.replace("i > 4 ? '#ff6a13' : '#fff'", "i > 4 ? '#ff6a13' : '#0f172a'")
rep('id="rNum" style="position:absolute;', 'id="rNum" style="color:#fff;position:absolute;')

# ---- background: clean light canvas with soft colour
a = s.index("function drawBG(t) {")
b = s.index("// ------------------------------------------------------------------ scene 1")
newbg = '''function drawBG(t) {
  const c = bgc, m = mood(t);
  c.globalAlpha = 1; c.fillStyle = '#f5f8fc'; c.fillRect(0, 0, W, H);
  const blobs = [[.14, .18, [255, 106, 19], .15], [.88, .22, [37, 99, 235], .12], [.72, .95, [16, 185, 129], .12], [.5, .55, m, .09]];
  blobs.forEach((bb, i) => {
    const x = W * (bb[0] + .04 * Math.sin(t * .22 + i * 2)), y = H * (bb[1] + .05 * Math.cos(t * .18 + i));
    const g = c.createRadialGradient(x, y, 0, x, y, 760); g.addColorStop(0, `rgba(${bb[2].join(',')},${bb[3]})`); g.addColorStop(1, `rgba(${bb[2].join(',')},0)`);
    c.fillStyle = g; c.fillRect(0, 0, W, H);
  });
  c.fillStyle = 'rgba(15,23,42,.07)';
  const off = (t * 6) % 48;
  for (let gx_ = -48; gx_ < W + 48; gx_ += 48) for (let gy_ = -48; gy_ < H + 48; gy_ += 48) { c.beginPath(); c.arc(gx_ + off, gy_ + off * .5, 1.6, 0, 7); c.fill(); }
}

'''
s = s[:a] + newbg + s[b:]

# ---- opening: a row of riders that fills up with the count
rep("""<div class="mono" style="margin-top:14px">WHO · about 30% of 1.19 million road deaths</div>`);""",
    """<div class="mono" style="margin-top:14px">WHO · powered two- and three-wheeler riders, about 30% of 1.19 million road deaths</div><div style="display:flex;gap:14px;justify-content:center;margin-top:44px">${Array.from({ length: 12 }, () => '<div class="bk" style="width:104px;height:48px;color:#cbd5e1">' + BIKE + '</div>').join('')}</div>`);""")
rep("document.getElementById('pn').textContent = fmt(300000 * eo(seg(t, S('n1') + .1, S('n1') + 3.2)))",
    "const pk = eo(seg(t, S('n1') + .1, S('n1') + 3.2)); P.big.querySelectorAll('.bk').forEach((e, i) => { e.style.color = pk > (i + .5) / 12 ? '#ef3b2d' : '#cbd5e1'; });\n  document.getElementById('pn').textContent = fmt(300000 * pk)")
open(p, 'w', encoding='utf-8', newline='\n').write(s)

p = 'build_audio.py'
s = open(p, encoding='utf-8').read()
rep('"Every year, over three hundred thousand riders of two and three-wheelers die on the road."', '"Every year, over three hundred thousand people riding motorbikes and scooters die on the road."')
rep('"Nobody taps, I\'m okay. So the phone sends the alert."', '"Nobody cancels it, so the alert goes out."')
open(p, 'w', encoding='utf-8', newline='\n').write(s)
print('ok')
