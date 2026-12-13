# Start a ride on the emulator, trigger a crash on the unit and screenshot the countdown.
#   powershell -File host\win\emu_alarm_shot.ps1 -Out alarm.png [-MainOut main.png]
# Assumes the emulator is up, the app installed and set up (emu_ride.ps1 -Setup) and the unit running.
# SPDX-License-Identifier: MIT
param([string]$Out = "$env:TEMP\emu_alarm.png", [string]$MainOut = "", [int]$After = 2)
$ProgressPreference = "SilentlyContinue"
$adb = "$env:LOCALAPPDATA\Android\Sdk\platform-tools\adb.exe"
& $adb shell cmd statusbar collapse
& $adb shell am start -n dev.ridersos.app/.MainActivity | Out-Null
Start-Sleep 2
# a finished incident leaves the alarm screen up: its big OK button cancels it
& $adb shell input tap 540 1760
Start-Sleep 3
& $adb shell am start -n dev.ridersos.app/.MainActivity | Out-Null
Start-Sleep 2
& $adb shell input tap 283 1561           # Start ride
Start-Sleep 10
if ($MainOut) { & $adb shell screencap -p /sdcard/rs.png; & $adb pull /sdcard/rs.png $MainOut | Out-Null; "main: $MainOut" }
foreach ($c in 'cancel', 'resolve') { try { Invoke-WebRequest http://localhost:8090/api/cmd -Method Post -Body $c -UseBasicParsing | Out-Null } catch { } }
Start-Sleep 1
Invoke-WebRequest http://localhost:8090/api/cmd -Method Post -Body "inject lowside" -UseBasicParsing | Out-Null
$seen = $false
for ($i = 0; $i -lt 40; $i++) {
  Start-Sleep -Milliseconds 700
  $top = (& $adb shell dumpsys activity activities | Select-String 'ResumedActivity' | Select-Object -First 1).Line
  if ($top -match 'AlarmActivity') { $seen = $true; break }
}
Start-Sleep $After
& $adb shell input swipe 540 260 540 10 120
Start-Sleep -Milliseconds 700
& $adb shell screencap -p /sdcard/rs.png
& $adb pull /sdcard/rs.png $Out | Out-Null
"alarm seen: $seen; saved $Out"
