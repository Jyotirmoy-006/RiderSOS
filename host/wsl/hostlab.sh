#!/bin/bash
# Build and run the Crash Lab and the failure debugger on the host (gcc), without the VM.
#   bash host/wsl/hostlab.sh [runs] [debug-scenarios...]
# SPDX-License-Identifier: MIT
set -e
REPO="$(cd "$(dirname "$0")/../.." && pwd)"
O=/tmp/rl
mkdir -p "$O"
cd "$REPO"
gcc -O2 -std=gnu11 -Wall -Wextra -Wno-unused-parameter -o "$O/crashlab" qnx/tools/crashlab.c qnx/common/detect.c qnx/common/sim.c -lm
gcc -O2 -std=gnu11 -o "$O/labdbg" host/wsl/labdbg.c qnx/common/detect.c qnx/common/sim.c -lm
n="${1:-200}"
shift || true
for s in "$@"; do
    echo "$s: $("$O/labdbg" "$s" 1000 | grep -c FAIL || true) failures in 1000 runs"
done
"$O/crashlab" -n "$n" -v
