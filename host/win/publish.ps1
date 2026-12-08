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
Cmd "cancel"; Cmd "inject corners"; Start-Sleep 14
Shot live "docs\img\riding.png" 30 1000
Cmd "inject lowside"; Start-Sleep 20
Shot live "docs\img\live.png" 30 1000
Shot lab "docs\img\lab.png" 20 1050
Cmd "cancel"
& powershell -ExecutionPolicy Bypass -File "$repo\host\win\build_site.ps1"
git add -A
git -c user.name="RiderSOS" -c user.email="ridersos@users.noreply.github.com" commit -qm $Message
$env:GIT_TERMINAL_PROMPT = "0"
git push origin main 2>&1 | Select-Object -Last 1
git log --oneline -1
