#!/bin/sh
# target-side: list black boxes and show the header of each (run with tcmd.sh)
ls -l /data/ridersos/incidents
for f in /data/ridersos/incidents/*.csv; do echo "== $f"; head -5 "$f"; done
cat /data/ridersos/incidents/*.sha256
