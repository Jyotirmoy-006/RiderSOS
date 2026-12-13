#!/bin/bash
# One command from a fresh checkout to a running RiderSOS unit (needs QNX SDP 8.0 in ~/qnx800, QEMU/KVM).
#   bash host/wsl/quickstart.sh
# Does what the README's "Build and run" lists, skipping steps that are already done, then prints
# the address to open. SPDX-License-Identifier: MIT
set -e
H="$(cd "$(dirname "$0")" && pwd)"
VM="${RIDERSOS_VM:-$HOME/ridersos-vm}"
[ -f "$HOME/.ssh/id_ed25519" ] || bash "$H/setup.sh"
echo "== build"; bash "$H/rider.sh" build >/dev/null
if [ ! -d "$VM/output" ]; then echo "== QNX image (first run only, several minutes)"; bash "$H/rider.sh" image; fi
echo "== boot"; bash "$H/rider.sh" up
echo "== deploy"; bash "$H/rider.sh" deploy
echo
echo "Ready. Open http://localhost:8090 and press 'Slide-out crash' on the Live ride tab."
echo "Then try the 'Real-time proof' tab (100% load, kill crashd) and the 'Crash Lab' tab."
