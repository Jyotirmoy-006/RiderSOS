import re
p='index.html'; s=open(p,encoding='utf-8').read()
def rep(a,b,cnt=1):
    global s
    assert s.count(a)>=1, a[:60]
    s=s.replace(a,b) if cnt==0 else s.replace(a,b,cnt)
# demo replay rate
rep("return D.seg1.f0 + (t - D.seg1.t0) * 10;","return D.seg1.f0 + (t - D.seg1.t0) * D.seg1.r;")
rep("return D.seg2.f0 + (t - D.seg2.t0) * 10;","return D.seg2.f0 + (t - D.seg2.t0) * D.seg2.r;")
# title cues follow the sentence
rep("const s0 = S('n6'), cues = [s0 + .2, s0 + 2.4, s0 + 5.5];","const s0 = S('n6'), d6 = E('n6') - S('n6'), cues = [s0 + .1, s0 + .30 * d6, s0 + .62 * d6];")
# chips quicker
rep("const st = cA + .3 + i * .75;","const st = cA + .2 + i * .5;")
rep("spark(i, CHIPS[i][1], seg(t, st + .15, st + .95)); document.getElementById('ct' + i).style.opacity = sm(seg(t, st + .9, st + 1.2));","spark(i, CHIPS[i][1], seg(t, st + .1, st + .65)); document.getElementById('ct' + i).style.opacity = sm(seg(t, st + .6, st + .85));")
rep("const sumT = cA + .3 + 5 * .75;","const sumT = cA + .2 + 5 * .5;")
rep("const cA = D.seg1.t1 - .1, cB = S('n9') - 1.3;","const cA = D.seg1.t1 - .7, cB = S('n9') - .5;")
# architecture: fit the screen, faster
a=s.index("const NODES = ["); b=s.index("AR.n = {};")
s=s[:a]+"""const NODES = [
  ['phone', 'Phone', 'sensor head (prototype)', '', 170, 600, '#8f97a4'],
  ['imud', 'imud', 'sensor link', 'PRIO 50', 510, 600, '#22d3ee'],
  ['crashd', 'crashd', 'crash detector', 'PRIO 60 · OWN CPU CORE', 960, 600, '#ff6a13'],
  ['sosd', 'sosd', 'countdown, alert, black box', 'PRIO 55', 1410, 600, '#22d3ee'],
  ['phone2', 'Phone', 'sends the SMS (modem)', '', 1750, 600, '#8f97a4'],
  ['watchd', 'watchd', 'supervisor, restarts anything that dies', 'PRIO 62', 960, 280, '#34d399']];
"""+s[b:]
rep("const w = n[0] === 'crashd' ? 330 : 300;","const w = n[0] === 'crashd' ? 330 : 260;")
rep("const X = { phone: 150, imud: 520, crashd: 960, sosd: 1400, phone2: 1760 }","const X = { phone: 170, imud: 510, crashd: 960, sosd: 1410, phone2: 1750 }")
rep("x1 = X[p[0]] + 155, x2 = X[p[1]] - 155, on","x1 = X[p[0]] + (p[0]==='crashd'?165:130), x2 = X[p[1]] - (p[1]==='crashd'?165:130), on")
rep("x1 = X[p[0]] + 155, x2 = X[p[1]] - 155;","x1 = X[p[0]] + (p[0]==='crashd'?165:130), x2 = X[p[1]] - (p[1]==='crashd'?165:130);")
a=s.index("function sceneArch(t)"); b=s.index("// ------------------------------------------------------------------ scene 5")
fn=s[a:b]
fn=re.sub(r"S\('n11'\) \+ (?=[\d.])", "S('n11') + .6*", fn)
fn=fn.replace("S('n11') + when[","S('n11') + .6*when[")
fn=fn.replace("const a = S('n11') - .9, b = S('n12') - .8, u = t - S('n11');","const a = S('n11') - .9, b = S('n12') - .5, u = (t - S('n11')) / .6;")
fn=fn.replace("xs = [520, 960, 1400][i]","xs = [510, 960, 1410][i]").replace("AR.bus.style.left = '520px'","AR.bus.style.left = '510px'").replace("(880 * sm","(900 * sm")
fn=fn.replace("y: n[5]","y: n[5]")
s=s[:a]+fn+s[b:]
rep("item(AR.mem, t, S('n11') + .6*5.0","item(AR.mem, t, S('n11') + .6*5.0") if "S('n11') + .6*5.0" in s else None
# mem card position
rep("{ x: 210, y: 830, tl: true, s0: .95, blur: 8, dy: 30, fo: .4 }","{ x: 210, y: 850, tl: true, s0: .95, blur: 8, dy: 30, fo: .4 }")
# physics timing
rep("const a = S('n12') - .8, b = S('n13') - .8, u = t - S('n12');","const a = S('n12') - .8, b = S('n13') - .5, u = (t - S('n12')) / .85;")
rep("const a = S('n13') - .8, b = S('n14') - .8, u = t - S('n13');","const a = S('n13') - .8, b = S('n14') - .5, u = (t - S('n13')) / .75;")
rep("const a = S('n14') - .8, b = S('n15') - .8, u = t - S('n14');","const a = S('n14') - .8, b = S('n15') - .5, u = (t - S('n14')) / .95;")
rep("const a = S('n15') - .8, b = S('n16') - .8, u = t - S('n15');","const a = S('n15') - .8, b = S('n16') - .5, u = t - S('n15');")
open(p,'w',encoding='utf-8').write(s)
print('ok')
