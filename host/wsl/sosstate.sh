#!/bin/bash
# Print the unit's alert state and headline (one telemetry frame).
# SPDX-License-Identifier: MIT
bash "$(dirname "$0")/api.sh" frame | python3 -c 'import json,sys; f=json.load(sys.stdin); s=f["sos"]; print("state", s["st"], "|", s["head"], "| auto-cancels", s.get("auto"), "| crashd checkpoint restores", s.get("ckpt"))'
