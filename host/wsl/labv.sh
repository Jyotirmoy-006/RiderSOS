#!/usr/bin/env bash
# Push the latest crashlab and run it verbose on the target: host/wsl/labv.sh [runs] [scenario]
# SPDX-License-Identifier: MIT
H="$(cd "$(dirname "$0")" && pwd)"
N="${1:-60}"
S="${2:-}"
bash "$H/rider.sh" push "$H/../../build/x86_64/crashlab" >/dev/null </dev/null
if [ -n "$S" ]; then
    bash "$H/rider.sh" ssh "/data/ridersos/bin/crashlab -n $N -v -s $S" </dev/null
else
    bash "$H/rider.sh" ssh "/data/ridersos/bin/crashlab -n $N -v" </dev/null
fi
