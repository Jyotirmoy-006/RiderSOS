#!/usr/bin/env bash
# Fault-injection check: full CPU load, killed processes, a frozen infotainment stack.
# Prints the unit's own numbers after each step. SPDX-License-Identifier: MIT
set -uo pipefail
H="$(cd "$(dirname "$0")" && pwd)"
api() { bash "$H/api.sh" "$@"; }
j() { bash "$H/api.sh" frame | python3 -c "import json,sys; f=json.load(sys.stdin); $1"; }

echo "== reset, infotainment at 100% on every core, ride"
api cmd reset stats >/dev/null; api cmd load 100 >/dev/null
api cmd inject ride >/dev/null
sleep 12
j 'd=f["det"];s=f["sh"];print("RT detector   p99 %s us  max %s us  misses %s  lost %s"%(d["p99"],d["max"],d["miss"],d["lost"]));print("shadow (same code, no RT prio) p99 %s us  max %s us  lost %s"%(s["p99"],s["max"],s["lost"]));print("infotainment fps",f["info"]["fps"])'

echo "== kill -9 crashd while riding"
api cmd kill crashd >/dev/null
sleep 2
j 'p=[x for x in f["proc"] if x["n"]=="crashd"][0];print("crashd restarts",p["rs"],"back in service",p["ms"],"ms; detector state",f["det"]["st"])'

echo "== kill sosd in the middle of a crash countdown"
api cmd inject lowside >/dev/null
for _ in $(seq 1 60); do
    st=$(j 'print(f["sos"]["st"])')
    [ "$st" = "2" ] && break
    sleep 0.5
done
sleep 3
j 'print("before kill: state %d, %.1f s left"%(f["sos"]["st"],f["sos"]["rem"]))'
api cmd kill sosd >/dev/null
sleep 1
j 'print("after restart: state %d, %.1f s left (countdown continued from shared memory)"%(f["sos"]["st"],f["sos"]["rem"]))'
j 'p=[x for x in f["proc"] if x["n"]=="sosd"][0];print("sosd restarts",p["rs"],"back in",p["ms"],"ms")'

echo "== freeze the infotainment"
api cmd hang infod >/dev/null
sleep 5
j 'p=[x for x in f["proc"] if x["n"]=="infod"][0];print("infod restarts",p["rs"],"back in",p["ms"],"ms")'
api cmd load 0 >/dev/null
api cmd cancel >/dev/null
echo "== recent events"
j 'print("\n".join("%-7s %s"%(e["src"],e["m"]) for e in f["ev"][-14:]))'
