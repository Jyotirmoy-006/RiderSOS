#!/bin/bash
# Which QEMU VMs are running (pid, folder, start time) - RiderSOS runs from ~/ridersos-vm.
# SPDX-License-Identifier: MIT
for p in $(pgrep -f qemu-system); do
    echo "$p $(readlink /proc/$p/cwd) started $(ps -o lstart= -p $p)"
done
uptime
