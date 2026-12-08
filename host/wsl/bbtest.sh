#!/usr/bin/env bash
# Two crashes back to back, copy the black boxes off the unit and verify the hash chain.
# SPDX-License-Identifier: MIT
H="$(cd "$(dirname "$0")" && pwd)"
KEY="$HOME/.ssh/id_ed25519"
OPTS=(-i "$KEY" -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -P 2223)
bash "$H/api.sh" cmd inject collision; echo; sleep 32
bash "$H/api.sh" cmd cancel; echo
bash "$H/api.sh" cmd inject rearend; echo; sleep 34
bash "$H/api.sh" cmd cancel; echo
OUT="$(mktemp -d)"
scp "${OPTS[@]}" 'root@127.0.0.1:/data/ridersos/incidents/*' "$OUT/" </dev/null
python3 "$H/../verify_blackbox.py" "$OUT"
