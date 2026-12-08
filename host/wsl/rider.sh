#!/usr/bin/env bash
# RiderSOS host helper (WSL2 Ubuntu or native Ubuntu). Usage:
#   host/wsl/rider.sh build       cross-compile everything with qcc (QNX SDP 8.0)
#   host/wsl/rider.sh image       create the QNX 8.0 x86_64 QEMU image with mkqnximage
#   host/wsl/rider.sh up          boot the image (KVM, 4 CPUs)
#   host/wsl/rider.sh deploy      copy binaries + console to /data/ridersos and start the unit
#   host/wsl/rider.sh ssh [cmd]   shell (or one command) on the target
#   host/wsl/rider.sh lab [n]     run the Crash Lab on the target (n runs per scenario)
#   host/wsl/rider.sh web         push only the console page (web/index.html)
#   host/wsl/rider.sh down        stop the image
#   host/wsl/rider.sh all         build + image + up + deploy
# SPDX-License-Identifier: MIT
set -euo pipefail
REPO="$(cd "$(dirname "$0")/../.." && pwd)"
SDP="${QNX_SDP:-$HOME/qnx800}"
VM="${RIDERSOS_VM:-$HOME/ridersos-vm}"
ARCH="${ARCH:-x86_64}"
KEY="$HOME/.ssh/id_ed25519"
SSH_OPTS=(-i "$KEY" -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR)
PORT=2223
D=/data/ridersos
env_sdp() {
    # shellcheck disable=SC1091
    source "$SDP/qnxsdp-env.sh" >/dev/null
}
tssh() { ssh "${SSH_OPTS[@]}" -p "$PORT" root@127.0.0.1 "$@"; }
wait_ssh() {
    for _ in $(seq 1 60); do
        if tssh -o ConnectTimeout=3 true 2>/dev/null; then return 0; fi
        sleep 2
    done
    echo "target did not answer on ssh :$PORT; console log:"; bash "$REPO/host/wsl/qemu_run.sh" log 30
    return 1
}
cmd_build() {
    env_sdp
    make -C "$REPO/qnx" ARCH="$ARCH" "$@"
    echo "built: $REPO/build/$ARCH"
}
cmd_image() {
    env_sdp
    mkdir -p "$VM"
    cd "$VM"
    mkqnximage --type=qemu --arch="$ARCH" --hostname=ridersos --ssh-ident="$KEY.pub" \
        --data-size=200 --build
}
cmd_up() {
    bash "$REPO/host/wsl/qemu_run.sh" start
    wait_ssh
    echo "RiderSOS unit is up: ssh -p $PORT root@127.0.0.1   console: http://localhost:8090"
}
cmd_stop_all() {
    tssh 'sh -s' <<EOF
mkdir -p $D/bin
mkdir -p $D/www
mkdir -p $D/incidents
slay -9 -f -Q watchd >/dev/null 2>&1
for p in imud crashd sosd webd infod ridesim crashlab hog; do slay -9 -f -Q \$p >/dev/null 2>&1; done
sleep 1
EOF
}
cmd_deploy() {
    cmd_stop_all
    scp "${SSH_OPTS[@]}" -P "$PORT" "$REPO/build/$ARCH/"* "root@127.0.0.1:$D/bin/"
    scp -r "${SSH_OPTS[@]}" -P "$PORT" "$REPO/web/"* "root@127.0.0.1:$D/www/"
    scp "${SSH_OPTS[@]}" -P "$PORT" "$REPO/qnx/scripts/start.sh" "root@127.0.0.1:$D/"
    tssh "chmod 755 $D/bin/*; sh $D/start.sh"
}
cmd_lab() {
    local n="${1:-200}"
    tssh "$D/bin/crashlab -n $n -j $D/www/lab.json"
}
case "${1:-}" in
    build) shift; cmd_build "$@" ;;
    image) cmd_image ;;
    up) cmd_up ;;
    deploy) cmd_deploy ;;
    prep) cmd_stop_all ;;
    push) shift; scp "${SSH_OPTS[@]}" -P "$PORT" "$@" "root@127.0.0.1:$D/bin/" ;;
    ssh) shift; tssh "$@" ;;
    lab) shift; cmd_lab "$@" ;;
    web) scp -r "${SSH_OPTS[@]}" -P "$PORT" "$REPO/web/"* "root@127.0.0.1:$D/www/" && echo "console updated (reload the page)" ;;
    down) bash "$REPO/host/wsl/qemu_run.sh" stop ;;
    all) cmd_build; cmd_image; cmd_up; cmd_deploy ;;
    *) sed -n '2,12p' "$0"; exit 1 ;;
esac
