#!/usr/bin/env bash
# Send one console command to the unit, or dump one telemetry frame.
#   host/wsl/api.sh cmd "inject lowside"
#   host/wsl/api.sh frame            (one /events frame, pretty printed)
#   host/wsl/api.sh status
# SPDX-License-Identifier: MIT
set -euo pipefail
URL="${RIDERSOS_URL:-http://127.0.0.1:8090}"
case "${1:-}" in
cmd) shift; curl -sS -X POST --data-binary "$*" "$URL/api/cmd" ;;
status) curl -fsS "$URL/api/status" ;;
frame) timeout 2 curl -fsS -N "$URL/events" 2>/dev/null | grep -m1 '^data:' | sed 's/^data: //' | python3 -m json.tool ;;
*) sed -n '2,6p' "$0"; exit 1 ;;
esac
