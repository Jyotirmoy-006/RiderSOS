# Tap a point on the emulator screen, wait, then screenshot.
#   powershell -File host\win\emu_tap.ps1 -X 283 -Y 1561 -Wait 10 -Out shot.png
# SPDX-License-Identifier: MIT
param([int]$X = -1, [int]$Y = -1, [int]$Wait = 6, [string]$Out = "$env:TEMP\emu_tap.png")
$adb = "$env:LOCALAPPDATA\Android\Sdk\platform-tools\adb.exe"
if ($X -ge 0) { & $adb shell input tap $X $Y }
Start-Sleep $Wait
& $adb shell screencap -p /sdcard/rs.png
& $adb pull /sdcard/rs.png $Out | Out-Null
"saved $Out"
