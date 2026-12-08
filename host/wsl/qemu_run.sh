#!/usr/bin/env bash
# Boot the RiderSOS QNX 8.0 x86_64 image detached, with user-mode networking (no root).
#   127.0.0.1:2223 -> guest ssh (22)
#   127.0.0.1:8090 -> guest console / dashboard (webd, 8080)
#   127.0.0.1:9000 -> guest sensor link (imud, 9000)   <- phone (via bridge or adb reverse)
# Loopback only: the Windows bridge (host/bridge/bridge.py) is the one door to the LAN.
# Usage: qemu_run.sh start|stop|status|log
# SPDX-License-Identifier: MIT
set -euo pipefail
VM="${RIDERSOS_VM:-$HOME/ridersos-vm}"
CPUS="${RIDERSOS_CPUS:-4}"
RAM="${RIDERSOS_RAM:-2048}"
cd "$VM"
case "${1:-status}" in
start)
    if [ -f output/qemu.pid ] && kill -0 "$(cat output/qemu.pid)" 2>/dev/null; then
        echo "already running (pid $(cat output/qemu.pid))"; exit 0
    fi
    accel=(-cpu max)
    [ -w /dev/kvm ] && accel=(--enable-kvm -cpu host)
    : > output/console.log
    setsid nohup qemu-system-x86_64 \
        "${accel[@]}" -smp "$CPUS" -m "$RAM" \
        -kernel output/ifs.bin \
        -drive file=output/disk-qemu.vmdk,if=ide,id=drv0 \
        -netdev user,id=net0,hostfwd=tcp:127.0.0.1:2223-:22,hostfwd=tcp:127.0.0.1:8090-:8080,hostfwd=tcp:127.0.0.1:9000-:9000 \
        -device virtio-net-pci,netdev=net0,mac=52:54:00:12:34:77 \
        -object rng-random,filename=/dev/urandom,id=rng0 -device virtio-rng-pci,rng=rng0 \
        -display none -monitor none -serial file:output/console.log \
        -pidfile output/qemu.pid \
        >output/qemu.stdout 2>&1 < /dev/null &
    sleep 1
    echo "started (pid $(cat output/qemu.pid 2>/dev/null || echo '?')), accel: ${accel[0]}"
    ;;
stop)
    if [ -f output/qemu.pid ]; then kill "$(cat output/qemu.pid)" 2>/dev/null || true; rm -f output/qemu.pid; fi
    echo stopped
    ;;
status)
    if [ -f output/qemu.pid ] && kill -0 "$(cat output/qemu.pid)" 2>/dev/null; then echo "running (pid $(cat output/qemu.pid))"; else echo "not running"; exit 1; fi
    ;;
log)
    tail -n "${2:-40}" output/console.log
    ;;
*) sed -n '2,8p' "$0"; exit 1 ;;
esac
