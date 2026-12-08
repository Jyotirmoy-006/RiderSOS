# With the app riding on the emulator (connected to the unit), start a crash scenario on the unit
# and screenshot the phone during the countdown.
#   powershell -File host\win\emu_crash.ps1 [-Scenario lowside] [-Out shot.png] [-After 3]
# SPDX-License-Identifier: MIT
param([string]$Scenario = "lowside", [string]$Out = "$env:TEMP\emu_alarm.png", [int]$After = 3)
$ProgressPreference = "SilentlyContinue"
$adb = "$env:LOCALAPPDATA\Android\Sdk\platform-tools\adb.exe"
foreach ($c in 'cancel', 'resolve') { try { Invoke-WebRequest http://localhost:8090/api/cmd -Method Post -Body $c -UseBasicParsing | Out-Null } catch { } }
Start-Sleep 1
Invoke-WebRequest http://localhost:8090/api/cmd -Method Post -Body "inject $Scenario" -UseBasicParsing | Out-Null
$seen = $false
for ($i = 0; $i -lt 60; $i++) {
  Start-Sleep 1
  $top = (& $adb shell dumpsys activity activities | Select-String 'ResumedActivity' | Select-Object -First 1).Line
  if ($top -match 'AlarmActivity') { $seen = $true; break }
}
Start-Sleep $After
& $adb shell screencap -p /sdcard/rs.png
& $adb pull /sdcard/rs.png $Out | Out-Null
"alarm on the phone: $seen after $i s; saved $Out"
