# Start a scenario on the unit and screenshot the live 3D scene after N seconds (real time).
#   powershell -File host\win\live_shot.ps1 -Scenario corners -After 12 -Out shot.png [-Tab live]
# SPDX-License-Identifier: MIT
param([string]$Scenario = "corners", [int]$After = 12, [string]$Out = "shot.png", [string]$Tab = "live", [string]$Extra = "")
$ProgressPreference = "SilentlyContinue"
$full = [IO.Path]::GetFullPath($Out)
if ($Scenario -ne "none") {
    foreach ($c in 'cancel', 'resolve') { try { Invoke-WebRequest http://localhost:8090/api/cmd -Method Post -Body $c -UseBasicParsing | Out-Null } catch { } }
    Start-Sleep 1
    $r = Invoke-WebRequest http://localhost:8090/api/cmd -Method Post -Body "inject $Scenario" -UseBasicParsing
    "inject ${Scenario}: $($r.Content.Trim())"
}
# the page needs a few seconds to warm up; open it early and wait the rest in the page
$wait = [Math]::Max(4000, $After * 1000)
node "$PSScriptRoot\shot.mjs" "http://localhost:8090/?tab=$Tab$Extra" $full $wait
