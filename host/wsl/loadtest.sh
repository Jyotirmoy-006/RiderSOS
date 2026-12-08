#!/usr/bin/env bash
# Timing with and without 100% infotainment load. SPDX-License-Identifier: MIT
H="$(cd "$(dirname "$0")" && pwd)"
api() { bash "$H/api.sh" "$@" >/dev/null; }
api cmd inject ride; sleep 3
api cmd reset stats; sleep 12
echo "-- idle"; bash "$H/timing.sh"
api cmd load 100; api cmd reset stats; sleep 15
echo "-- infotainment 100% on all cores"; bash "$H/timing.sh"
api cmd load 0
