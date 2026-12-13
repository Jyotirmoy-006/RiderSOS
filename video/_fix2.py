import io
p = r'c:\projects\qnx2\video\index.html'
t = io.open(p, encoding='utf-8').read()
def rep(a, b):
    global t
    if a not in t:
        print('MISSING:', a[:80]); return
    t = t.replace(a, b)
rep("mk('div', 'card', 'width:480px;height:330px;text-align:center'", "mk('div', 'card', 'position:absolute;left:0;top:0;width:480px;height:330px;text-align:center'")
rep("mk('div', 'card', `width:${w}px;height:200px;text-align:center;border-color:${n[6]}55`", "mk('div', 'card', `position:absolute;left:0;top:0;width:${w}px;height:200px;text-align:center;border-color:${n[6]}55`")
rep("const logoY = lerp(440, 190, move)", "const logoY = lerp(385, 190, move)")
rep("{ x: W / 2, y: 440, s0: .4, blur: 22 }", "{ x: W / 2, y: 385, s0: .4, blur: 22 }")
rep("translate(${W / 2}px,${lerp(620, 330, move)}px)", "translate(${W / 2}px,${lerp(660, 330, move)}px)")
rep("{ x: W / 2, y: 620, blur: 0, s0: 1 }", "{ x: W / 2, y: 660, blur: 0, s0: 1 }")
rep("translate(${W / 2}px,${lerp(780, 485, move)}px)", "translate(${W / 2}px,${lerp(850, 485, move)}px)")
rep("{ x: W / 2, y: 780, blur: 8 }", "{ x: W / 2, y: 850, blur: 8 }")
rep("gr.addColorStop(0, 'rgba(255,200,130,.55)')", "gr.addColorStop(0, 'rgba(255,200,130,.30)')")
io.open(p, 'w', encoding='utf-8', newline='\n').write(t)
print('saved')
