#!/bin/sh
# Runs ON THE QNX TARGET. Starts the RiderSOS unit from /data/ridersos.
#   sh /data/ridersos/start.sh
# SPDX-License-Identifier: MIT
D=/data/ridersos
slay -9 -f -Q watchd >/dev/null 2>&1
for p in imud crashd sosd webd infod ridesim crashlab hog; do
    slay -9 -f -Q "$p" >/dev/null 2>&1
done
sleep 1
mkdir -p $D/incidents
# watchd (prio 62) creates the shared state and starts every process at its own priority.
# crashd is pinned to CPU 3 (CPU 0 also services interrupts, in a VM the virtio and timer ones); everything else floats.
"$D/bin/watchd" -b "$D/bin" -w "$D/www" -c 0x8 >"$D/watchd.log" 2>&1 &
sleep 2
echo "RiderSOS unit running."
echo "  status  : cat /dev/sos"
echo "  console : http://localhost:8090 (from the host)"
echo "  logs    : slog2info -b sosd ; slog2info -b crashd ; $D/watchd.log"