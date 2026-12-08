# Start a scenario, then load the console and evaluate a JS expression after N seconds.
#   powershell -File host\win\probe.ps1 -Scenario lowside -After 25 -Expr "..." [-Out shot.png]
# SPDX-License-Identifier: MIT
param([string]$Scenario = "lowside", [int]$After = 25, [string]$Expr = "1", [string]$Out = "$env:TEMP\probe.png")
$ProgressPreference = "SilentlyContinue"
if ($Scenario -ne "none") {
    foreach ($c in 'cancel', 'resolve') { try { Invoke-WebRequest http://localhost:8090/api/cmd -Method Post -Body $c -UseBasicParsing | Out-Null } catch { } }
    Start-Sleep 1
    Invoke-WebRequest http://localhost:8090/api/cmd -Method Post -Body "inject $Scenario" -UseBasicParsing | Out-Null
}
$env:EVAL = $Expr
node "$PSScriptRoot\shot.mjs" "http://localhost:8090/" $Out ($After * 1000) 2>&1 | Select-String 'EVAL|saved|EXC'
Remove-Item env:EVAL
