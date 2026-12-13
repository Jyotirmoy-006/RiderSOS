# Close the notification shade, open the RiderSOS app and screenshot it.
#   powershell -File host\win\emu_shot.ps1 -Out shot.png
# SPDX-License-Identifier: MIT
param([string]$Out = "$env:TEMP\emu_shot.png")
$adb = "$env:LOCALAPPDATA\Android\Sdk\platform-tools\adb.exe"
& $adb shell cmd statusbar collapse
& $adb shell input keyevent 3
Start-Sleep 2
& $adb shell am start -n dev.ridersos.app/.MainActivity | Out-Null
Start-Sleep 3
& $adb shell screencap -p /sdcard/rs.png
& $adb pull /sdcard/rs.png $Out | Out-Null
"saved $Out"
