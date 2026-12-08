#!/usr/bin/env python3
"""
Verify RiderSOS black-box records: every CSV must match its .sha256 file, and each record
must name the previous record's hash (prev_sha256), so one edited or deleted record breaks
the chain.

    python host/verify_blackbox.py <folder with INC-*.csv and INC-*.sha256>
    scp -P 2223 'root@127.0.0.1:/data/ridersos/incidents/*' ./incidents   # copy them off the unit

SPDX-License-Identifier: MIT
"""
import hashlib
import pathlib
import re
import sys


def main(folder):
    d = pathlib.Path(folder)
    files = sorted(d.glob("INC-*.csv"))
    if not files:
        print("no INC-*.csv files in", d)
        return 1
    bad = 0
    prev = None
    notes = []
    for f in files:
        data = f.read_bytes()
        h = hashlib.sha256(data).hexdigest()
        side = f.with_suffix(".sha256")
        words = side.read_text().split() if side.exists() else []
        stored = words[0] if words else None          # missing or empty .sha256 counts as a failure, not a crash
        m = re.search(rb"prev_sha256 (\S+)", data)
        link = m.group(1).decode() if m else "?"
        ok_hash = stored == h
        ok_link = prev is None or link == "genesis" or link == prev
        if prev is None and link not in ("genesis", "?"):
            notes.append(f"{f.name}: its predecessor ({link[:16]}) is not in this folder, so the start of the chain cannot be verified")
        state = "OK " if ok_hash and ok_link else "BAD"
        if state == "BAD":
            bad += 1
        why = [] if ok_hash else ["content does not match its .sha256" if stored else "missing or empty .sha256 file"]
        if not ok_link:
            why.append(f"chain broken: expects previous {link[:16]}, previous record is {prev[:16]}")
        print(f"{state} {f.name}  sha256 {h[:16]}  prev {link[:16]}  {'; '.join(why)}")
        prev = h
    for n in notes:
        print("NOTE", n)
    print("NOTE integrity only: a hash chain shows edits and gaps inside the records you have. It does not prove who wrote them.")
    print(f"\n{len(files)} records, {bad} problem(s). 'genesis' marks the first record after a unit restart.")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1] if len(sys.argv) > 1 else "."))
