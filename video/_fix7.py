import re
def edit(p, pairs):
    s = open(p, encoding='utf-8').read()
    for a, b in pairs:
        assert a in s, (p, a[:50])
        s = s.replace(a, b)
    open(p, 'w', encoding='utf-8', newline='\n').write(s)

edit('build_audio.py', [
    ('"Every year, three hundred thousand two-wheeler riders die on the road."', '"Every year, over three hundred thousand riders of two and three-wheelers die on the road."'),
    ('"Seventy-five thousand of them in India."', '"In India alone, more than eighty thousand, in twenty twenty-four."'),
    ('"And the first hour matters. Half of these deaths could be avoided, if help arrives in time."',
     '"And time matters. India\'s own road ministry says about fifty thousand road deaths a year could be avoided, with treatment in time."'),
])
edit('index.html', [
    ("in India alone, in 2022", "in India alone, in 2024"),
    ("two-wheeler riders killed · 168,491 road deaths in total", "two-wheeler riders killed · MoRTH, Road Accidents in India 2024"),
    ("fmt(75000 * eo(seg(t, S('n2') - .05, S('n2') + 2.4)))", "fmt(81740 * eo(seg(t, S('n2') - .05, S('n2') + 2.4))) + (t > S('n2') + 2.4 ? '+' : '')"),
    ("two-wheeler riders die on the world's roads every year", "riders of two- and three-wheelers die on the world's roads every year"),
    ('<div class="lg" style="font-size:150px">1 HOUR</div>', '<div class="lg" style="font-size:112px;line-height:1">GOLDEN<br>HOUR</div>'),
])
s = open('index.html', encoding='utf-8').read()
a = s.index('P.htxt = mk(')
b = s.index('\n', a)
new = ("P.htxt = mk('div', '', 'position:absolute;left:640px;top:110px;width:860px', "
       "`<div class=\"md\" style=\"font-size:64px;line-height:1.08\">About <span class=\"or\">50,000</span> road deaths a year could be avoided with timely treatment</div>"
       "<div class=\"mono\" style=\"margin-top:24px\">AIIMS-Delhi-led committee, as cited by the Road Transport Minister, 2026</div>`, P.hour);")
s = s[:a] + new + s[b:]
open('index.html', 'w', encoding='utf-8', newline='\n').write(s)
print('ok')
