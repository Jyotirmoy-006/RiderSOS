import io, sys
p = r'c:\projects\qnx2\video\index.html'
t = io.open(p, encoding='utf-8').read()
def rep(a, b):
    global t
    if a not in t:
        print('MISSING:', a[:70]); return
    t = t.replace(a, b)
rep("const e = document.createElement(tag); if (cls) e.className = cls;",
    "const e = tag === 'svg' ? document.createElementNS('http://www.w3.org/2000/svg', 'svg') : document.createElement(tag); if (cls) e.className = cls;")
rep("{ x: 1590, y: 560, tl: true, fi: .5, fo: .35, blur: 8, s0: .85 }", "{ x: 1590, y: 270, tl: true, fi: .5, fo: .35, blur: 8, s0: .85 }")
rep("{ x: 1604, y: 560, tl: true, dy: 80, blur: 6, s0: .9, fo: .5 }", "{ x: 1645, y: 620, tl: true, dy: 80, blur: 6, s0: .9, fo: .5 }")
rep("{ x: 1590, y: 560, tl: true, dy: 40, blur: 8 }", "{ x: 1590, y: 270, tl: true, dy: 40, blur: 8 }")
rep("width:300px;height:600px;border-radius:34px;overflow:hidden;box-shadow:0 30px 80px rgba(0,0,0,.7),0 0 0 7px #15171c,0 0 0 8px #3a3f4a;background:#000', `<img src=\"/video/assets/phone_alarm.png\" style=\"width:300px;height:667px;display:block;margin-top:-30px\">`",
    "width:220px;height:440px;border-radius:30px;overflow:hidden;box-shadow:0 30px 80px rgba(0,0,0,.7),0 0 0 6px #15171c,0 0 0 7px #3a3f4a;background:#000', `<img src=\"/video/assets/phone_alarm.png\" style=\"width:220px;height:489px;display:block;margin-top:-20px\">`")
rep("""  item(DM.pipTag, t, K.countdown + .5, K.dispatch + 1.6, { x: 1606, y: 1186 - 586 + 20, tl: true, blur: 3, s0: 1 });
  DM.pipTag.style.transform = `translate(1606px,1088px)`; if (!(t > K.countdown && t < K.dispatch + 1.7)) DM.pipTag.style.opacity = 0;
  DM.pipTag.style.top = '0px';""",
"""  item(DM.pipTag, t, K.countdown + .5, K.dispatch + 1.6, { x: 1290, y: 1010, tl: true, blur: 3, s0: 1 });
  if (!(t > K.countdown && t < K.dispatch + 1.7)) DM.pipTag.style.opacity = 0;""")
rep("  DM.tilt.style.display = inSeg2 ? 'block' : 'none'; DM.tB.style.display = inSeg1 ? 'block' : 'none';",
    "  const stNow = f ? f.sos.st : 0, calm = !(inSeg2 && stNow >= 2);\n  DM.tilt.style.display = calm ? 'block' : 'none'; DM.tA.style.display = calm ? 'block' : 'none'; DM.tB.style.display = inSeg1 ? 'block' : 'none';")
rep("left:1000px;top:580px;width:470px;height:260px;text-align:center;border-color:#14573f", "left:1000px;top:290px;width:470px;height:260px;text-align:center;border-color:#14573f")
rep("let gv = 60 + (R() - .5) * 4 - 90 * Math.exp(-Math.pow((x - spike) / 14, 2)) - (drop ? 30 * Math.exp(-Math.pow((x - spike - 40) / 40, 2)) : 0);",
    "let gv = 100 + (R() - .5) * 4 - 78 * Math.exp(-Math.pow((x - spike) / 14, 2)) - (drop ? 22 * Math.exp(-Math.pow((x - spike - 40) / 40, 2)) : 0);")
rep("let tv = 220 - (R() - .5) * 3; if (drop) tv = 220 - 140 * sm((x - spike - 60) / 90) - (R() - .5) * 3; else tv = 220 - 6 * Math.exp(-Math.pow((x - spike - 30) / 30, 2)) - (R() - .5) * 3;",
    "let tv = 225 - (R() - .5) * 3; if (drop) tv = 225 - 88 * sm((x - spike - 60) / 90) - (R() - .5) * 3; else tv = 225 - 6 * Math.exp(-Math.pow((x - spike - 30) / 30, 2)) - (R() - .5) * 3;")
rep("AR.sup = [0, 1, 2].map(", "AR.bus = mk('div', 'abs', 'height:3px;background:repeating-linear-gradient(90deg,#34d39988 0 10px,transparent 10px 20px)', '', AR.root);\nAR.sup = [0, 1, 2].map(")
rep("  item(AR.mem, t, S('n11') + 5.0, b,",
    "  AR.bus.style.left = '520px'; AR.bus.style.top = '371px'; AR.bus.style.width = (880 * sm(seg(t, S('n11') + 4.8, S('n11') + 5.6))) + 'px'; AR.bus.style.opacity = clamp(1 - (t - (b - .5)) / .5);\n  item(AR.mem, t, S('n11') + 5.0, b,")
io.open(p, 'w', encoding='utf-8', newline='\n').write(t)
print('saved')
