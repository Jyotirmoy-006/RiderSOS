"""Apply literal replacements from a JSON list [[file, old, new], ...]: python host/win/edit.py edits.json
SPDX-License-Identifier: MIT"""
import json, pathlib, sys

root = pathlib.Path(__file__).resolve().parents[2]
ok = True
for f, old, new in json.loads(pathlib.Path(sys.argv[1]).read_text(encoding="utf-8")):
    p = root / f
    s = p.read_text(encoding="utf-8")
    if old not in s:
        print("NOT FOUND in", f, ":", old[:70].replace("\n", "\\n"))
        ok = False
        continue
    p.write_text(s.replace(old, new, 1), encoding="utf-8", newline="\n")
    print("ok", f, ":", old[:50].replace("\n", "\\n"))
sys.exit(0 if ok else 1)
