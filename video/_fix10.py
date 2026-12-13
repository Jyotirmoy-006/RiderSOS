import re
p = 'index.html'
s = open(p, encoding='utf-8').read()
def rep(a, b):
    global s
    assert a in s, a[:70]
    s = s.replace(a, b)
# riders strip: unlit = grey and faint
rep("e.style.color = pk > (i + .5) / 12 ? '#ef3b2d' : '#cbd5e1';", "const on_ = pk > (i + .5) / 12; e.style.color = '#ef3b2d'; e.style.filter = on_ ? 'none' : 'grayscale(1)'; e.style.opacity = on_ ? 1 : .3;")
rep("width:104px;height:48px;color:#cbd5e1", "width:130px;height:60px;color:#ef3b2d")
# double offset bugs: items already translate to (x, y)
rep("`position:absolute;left:${x}px;top:260px;width:760px;height:470px;border-color:${tcol}55`", "`position:absolute;left:0;top:0;width:760px;height:470px;border-color:${tcol}55`")
rep("`position:absolute;left:${(i % 3) * 500}px;top:${Math.floor(i / 3) * 290}px;width:470px;height:260px;text-align:center`", "`position:absolute;left:0;top:0;width:470px;height:260px;text-align:center`")
# countdown label inside the ring, unit state card taller
rep('<div class="sm" style="position:absolute;left:0;top:262px;width:330px;text-align:center;color:#ffb3a8">seconds to cancel</div>', '<div class="sm" style="position:absolute;left:0;top:252px;width:330px;text-align:center;color:#ffd5cf;font-size:21px;letter-spacing:2px">seconds to cancel</div>')
rep("width:330px;height:118px;margin-bottom:18px;text-align:center', `<div class=\"sm\" style=\"margin-top:12px\">Unit state</div><div class=\"lg gr\" id=\"dState\" style=\"font-size:56px;margin-top:6px\">", "width:330px;height:150px;margin-bottom:18px;text-align:center', `<div class=\"sm\" style=\"margin-top:12px\">Unit state</div><div class=\"lg gr\" id=\"dState\" style=\"font-size:50px;margin-top:6px;line-height:.95\">")
rep("'sends the SMS (modem)'", "'sends the SMS'")
open(p, 'w', encoding='utf-8', newline='\n').write(s)
print('ok')
