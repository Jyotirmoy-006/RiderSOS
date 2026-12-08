#!/bin/sh
# target-side quick status (run with host/wsl/tcmd.sh host/wsl/t_status.sh)
pidin -f aNpl | grep -E "watchd|imud|crashd|sosd|webd|infod|ridesim" 
echo ----
cat /dev/sos
echo ----
cat /data/ridersos/watchd.log | tail -5
ls /data/ridersos /data/ridersos/bin
