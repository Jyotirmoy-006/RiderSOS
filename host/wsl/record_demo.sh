#!/usr/bin/env bash
# Record a real session from the running unit for the public (offline) demo site:
# telemetry frames during a slide-out crash, the Crash Lab results and the black box.
#   host/wsl/record_demo.sh [scenario] [seconds]
# Output: site/demo/  (frames.jsonl, lab.json, <incident>.csv / .sha256)
# SPDX-License-Identifier: MIT
set -uo pipefail
H="$(cd "$(dirname "$0")" && pwd)"
REPO="$H/../.."
OUT="$REPO/site/demo"
SCN="${1:-lowside}"
SECS="${2:-42}"
URL=http://127.0.0.1:8090
KEY="$HOME/.ssh/id_ed25519"
OPTS=(-i "$KEY" -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -P 2223)
mkdir -p "$OUT"
rm -f "$OUT"/*
api() { curl -sS -X POST --data-binary "$*" "$URL/api/cmd" >/dev/null; }
api countdown 10
api cancel
api reset stats
sleep 1
timeout "$SECS" curl -sS -N "$URL/events" | sed -n 's/^data: //p' > "$OUT/frames.jsonl" &
REC=$!
sleep 1
api inject "$SCN"
sleep 1
curl -sS "$URL/course.json" -o "$OUT/course.json"
wait $REC
api countdown 15
api cancel
# the recording is cut by a timeout: drop a last line that may be incomplete
sed -i '$ d' "$OUT/frames.jsonl"
echo "frames: $(wc -l < "$OUT/frames.jsonl")"
curl -sS "$URL/lab.json" -o "$OUT/lab.json"
sleep 12   # let the black box finish
F=$(tail -n 1 "$OUT/frames.jsonl" | python3 -c 'import json,sys; f=json.load(sys.stdin); print(f["inc"][0]["file"] if f["inc"] else "")')
if [ -n "$F" ]; then
    scp "${OPTS[@]}" "root@127.0.0.1:/data/ridersos/incidents/$F.csv" "root@127.0.0.1:/data/ridersos/incidents/$F.sha256" "$OUT/" </dev/null
else
    LAST=$(ssh "${OPTS[@]/-P/-p}" root@127.0.0.1 'ls -t /data/ridersos/incidents/*.csv | head -1' </dev/null)
    echo "no file in last frame; newest on unit: $LAST"
fi
ls -la "$OUT"
