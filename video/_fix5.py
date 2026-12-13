import sys
for p in ('index.html', 'build_audio.py'):
    s = open(p, encoding='utf-8-sig').read()
    out = bytearray()
    for ch in s:
        try:
            out += ch.encode('cp1252')
        except UnicodeEncodeError:
            if ord(ch) < 256:
                out.append(ord(ch))
            else:
                out += ch.encode('utf-8')
    try:
        fixed = out.decode('utf-8')
    except UnicodeDecodeError as e:
        print(p, 'cannot repair', e); continue
    open(p, 'w', encoding='utf-8', newline='\n').write(fixed)
    print(p, 'repaired', sum(1 for c in fixed if ord(c) > 127), 'non-ascii chars')
