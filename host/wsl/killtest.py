#!/usr/bin/env python3
"""Restart-safety checks on the live unit (console API on :8090).

 1. kill -9 crashd while it is observing a crash (between trigger and verdict): the crash must
    still be reported, by the restarted crashd continuing from its checkpoint.
 2. kill -9 sosd in the middle of the countdown: help must still go out on time (countdown from
    an absolute deadline). Measures the countdown with the host clock.
 3. low-speed drop, the rider lifts the bike and rides off: the countdown must end by itself.

  python3 host/wsl/killtest.py [--runs N]
SPDX-License-Identifier: MIT
"""
import json, sys, time, urllib.request

URL = "http://127.0.0.1:8090"


def cmd(c):
    req = urllib.request.Request(URL + "/api/cmd", data=c.encode(), method="POST")
    return urllib.request.urlopen(req, timeout=5).read().decode(errors="replace")


def frames(timeout):
    """yield telemetry frames from the SSE stream until timeout seconds pass"""
    end = time.time() + timeout
    with urllib.request.urlopen(URL + "/events", timeout=10) as r:
        for raw in r:
            line = raw.decode(errors="replace").strip()
            if line.startswith("data:"):
                try:
                    yield json.loads(line[5:])
                except ValueError:
                    pass
            if time.time() > end:
                return


def idle():
    for c in ("cancel", "resolve"):
        try:
            cmd(c)
        except Exception:
            pass
    time.sleep(1.5)


def events(f, pat):
    return [e["m"] for e in f.get("ev", []) if pat in e["m"]]


def test_crashd(runs):
    ok = 0
    for i in range(runs):
        idle()
        n0 = None
        cmd("inject lowside")
        killed = None
        result = "no verdict"
        for f in frames(60):
            if n0 is None:
                n0 = f["det"]["crash"]
            if killed is None and f["det"]["st"] == 2:          # DS_OBSERVE: trigger seen, deciding
                time.sleep(0.3)
                cmd("kill crashd")
                killed = time.time()
                continue
            if killed and f["sos"]["st"] in (2, 3):             # countdown / dispatched
                result = "crash reported %.1f s after the kill (detector restarts %s, checkpoint restores %s)" % (
                    time.time() - killed, [p["rs"] for p in f["proc"] if p["n"] == "crashd"][0], f["sos"].get("ckpt"))
                ok += 1
                break
        print("  run %d: %s" % (i + 1, result if killed else "never reached OBSERVE"))
    print("crashd killed mid-incident: %d / %d crashes still reported" % (ok, runs))
    return ok == runs


def test_sosd():
    idle()
    cmd("inject lowside")
    t_cd = None
    killed = False
    for f in frames(90):
        st = f["sos"]["st"]
        if t_cd is None and st == 2:
            t_cd = time.time()
            cd = f["sos"]["cd"]
        if t_cd and not killed and time.time() - t_cd > 5.0:
            cmd("kill sosd")
            killed = True
        if t_cd and st == 3:
            took = time.time() - t_cd
            print("sosd killed 5 s into a %d s countdown: help called after %.2f s (error %+.2f s)" % (cd, took, took - cd))
            cmd("resolve")
            return abs(took - cd) < 0.6
    print("sosd test: countdown never ended")
    return False


def test_rideaway():
    idle()
    cmd("inject pickup")
    seen = False
    for f in frames(90):
        st = f["sos"]["st"]
        if st == 2:
            seen = True
        if seen and st == 4:                                   # RESOLVED
            print("pickup: %s" % f["sos"]["head"])
            return "rode away" in f["sos"]["head"]
        if st == 3:
            print("pickup: help was called - ride-away not recognised (%s)" % f["sos"]["head"])
            cmd("resolve")
            return False
    print("pickup: no countdown seen")
    return False


if __name__ == "__main__":
    runs = int(sys.argv[sys.argv.index("--runs") + 1]) if "--runs" in sys.argv else 5
    r1 = test_crashd(runs)
    r2 = test_sosd()
    r3 = test_rideaway()
    idle()
    print("RESULT", "PASS" if (r1 and r2 and r3) else "FAIL")
