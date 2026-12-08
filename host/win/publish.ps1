# Refresh README screenshots from the live unit, rebuild the demo site, commit and push.
#   powershell -File host\win\publish.ps1 -Message "commit message"
# SPDX-License-Identifier: MIT
param([string]$Message = "Update")
$ErrorActionPreference = "Continue"
$ProgressPreference = "SilentlyContinue"
$repo = Resolve-Path "$PSScriptRoot\..\.."
Set-Location $repo
function Cmd($c) { Invoke-WebRequest http://localhost:8090/api/cmd -Method Post -Body $c -UseBasicParsing | Out-Null }
function Shot($tab, $out, $frames, $h) { & powershell -ExecutionPolicy Bypass -File "$repo\host\win\shot.ps1" -Tab $tab -Out $out -Frames $frames -H $h *> $null }
$ls = "$repo\host\win\live_shot.ps1"
& powershell -ExecutionPolicy Bypass -File $ls -Scenario corners -After 12 -Out "docs\img\riding.png"
& powershell -ExecutionPolicy Bypass -File $ls -Scenario lowside -After 25 -Out "docs\img\live.png"
node "$repo\host\win\shot.mjs" "http://localhost:8090/?tab=proof" "$repo\docs\img\proof.png" 5000
node "$repo\host\win\shot.mjs" "http://localhost:8090/?tab=lab" "$repo\docs\img\lab.png" 4000
foreach ($c in 'cancel','resolve') { try { Cmd $c } catch { } }
& powershell -ExecutionPolicy Bypass -File "$repo\host\win\build_site.ps1"
git add -A
git -c user.name="RiderSOS" -c user.email="ridersos@users.noreply.github.com" commit -qm $Message
$env:GIT_TERMINAL_PROMPT = "0"
git push origin main 2>&1 | Select-Object -Last 1
git log --oneline -1
