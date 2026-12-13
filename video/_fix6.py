p = 'index.html'
s = open(p, encoding='utf-8').read()
a = "CL.url = mk('div', 'abs', 'white-space:nowrap;text-align:center',"
assert a in s
s = s.replace(a, "CL.url = mk('div', 'abs', 'width:1560px;text-align:center;white-space:normal',")
open(p, 'w', encoding='utf-8', newline='\n').write(s)
print('ok')
