#!/usr/bin/env bash
# Rebuild (showing only warnings/errors) and redeploy the unit. SPDX-License-Identifier: MIT
H="$(cd "$(dirname "$0")" && pwd)"
bash "$H/rider.sh" build 2>&1 | grep -E -A4 'warning:|error:' || true
bash "$H/rider.sh" deploy >/dev/null 2>&1 && echo "deployed"
sleep 3
