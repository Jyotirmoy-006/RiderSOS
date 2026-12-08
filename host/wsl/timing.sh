#!/usr/bin/env bash
# Print the unit's timing counters (one telemetry frame). SPDX-License-Identifier: MIT
H="$(cd "$(dirname "$0")" && pwd)"
bash "$H/api.sh" frame | python3 -c '
import json, sys
f = json.load(sys.stdin)
for k in ("det", "sh"):
    d = f[k]
    print(k, {x: d[x] for x in ("miss", "hmiss", "hdel", "tmax", "jit", "p50", "p99", "p999", "max", "n", "lost")})
print("sos", {x: f["sos"][x] for x in ("last", "smax")}, "host stalls", f["stall"])
'
