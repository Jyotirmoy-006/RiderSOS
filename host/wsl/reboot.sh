#!/usr/bin/env bash
# Stop and boot the QNX VM, then deploy and start the unit. SPDX-License-Identifier: MIT
H="$(cd "$(dirname "$0")" && pwd)"
bash "$H/qemu_run.sh" stop >/dev/null 2>&1
pkill -f "qemu-system-x86_64.*ridersos" 2>/dev/null
sleep 2
bash "$H/rider.sh" up </dev/null >"$HOME/rider-up.log" 2>&1
tail -1 "$HOME/rider-up.log"
bash "$H/rider.sh" deploy </dev/null >"$HOME/rider-deploy.log" 2>&1 && echo "unit deployed"
