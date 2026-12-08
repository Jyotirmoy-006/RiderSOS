#!/bin/bash
# Seconds from the crash verdict to sosd's "ridden again" rule, per scenario (needs hostlab.sh first).
#   bash host/wsl/rideaway.sh [runs] scenario...
# SPDX-License-Identifier: MIT
n="${1:-500}"; shift
for s in "$@"; do
    RIDEAWAY=1 /tmp/rl/labdbg "$s" "$n" | awk -v s="$s" '
        /never/ { never++ ; next }
        { v = $2; n++; sum += v; if (min == "" || v < min) min = v; if (v > max) max = v; if (v < 15) under++ }
        END { printf "%-10s runs %d  ridden-again %d (never %d)  min %.1f s  mean %.1f s  max %.1f s  inside 15 s window %d\n",
                     s, n + never, n, never, min, n ? sum / n : 0, max, under }'
done
