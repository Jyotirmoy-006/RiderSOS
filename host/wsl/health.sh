#!/bin/bash
# Is the RiderSOS unit up? ssh, processes, console. Restarts the unit software if the VM is up
# but the console does not answer; reboots the VM if ssh does not answer.
#   bash host/wsl/health.sh
# SPDX-License-Identifier: MIT
H="$(cd "$(dirname "$0")" && pwd)"
if ! timeout 15 bash "$H/rider.sh" ssh true </dev/null >/dev/null 2>&1; then
    echo "ssh: no answer - rebooting the VM"
    bash "$H/reboot.sh" 2>&1 | tail -1
    bash "$H/rider.sh" deploy 2>&1 | tail -1
fi
timeout 15 bash "$H/rider.sh" ssh "pidin -f aN 2>/dev/null | grep -E 'watchd|crashd|sosd|webd|imud|infod' | sort | uniq -c" </dev/null
if ! curl -fsS -m 5 http://127.0.0.1:8090/api/status >/dev/null; then
    echo "console: no answer - restarting the unit software"
    bash "$H/rider.sh" deploy 2>&1 | tail -1
    sleep 3
fi
curl -fsS -m 5 http://127.0.0.1:8090/api/status >/dev/null && echo "console: up" || echo "console: still down"
