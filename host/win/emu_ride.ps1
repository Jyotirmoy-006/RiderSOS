# Run the Android app on the emulator against the live unit and screenshot it.
#   powershell -File host\win\emu_ride.ps1 [-Out shot.png] [-Wait 8] [-NoStart]
# The emulator reaches the host as 10.0.2.2, where QEMU forwards the unit's sensor link (:9000).
# SPDX-License-Identifier: MIT
param([string]$Out = "$env:TEMP\emu.png", [int]$Wait = 8, [switch]$NoStart, [switch]$Setup)
$adb = "$env:LOCALAPPDATA\Android\Sdk\platform-tools\adb.exe"
$pkg = "dev.ridersos.app"
if ($Setup) {
  foreach ($p in 'ACCESS_FINE_LOCATION', 'ACCESS_COARSE_LOCATION', 'SEND_SMS', 'POST_NOTIFICATIONS') { & $adb shell pm grant $pkg "android.permission.$p" 2>$null }
  $xml = "<?xml version='1.0' encoding='utf-8' standalone='yes' ?><map><string name='unit'>10.0.2.2:9000</string><string name='rider'>Demo Rider</string><string name='blood'>B+</string><string name='contacts'>+15555550100</string></map>"
  & $adb shell am force-stop $pkg
  $xml | & $adb shell "run-as $pkg sh -c 'mkdir -p shared_prefs && cat > shared_prefs/ridersos.xml'"
  & $adb emu geo fix 77.5946 12.9716 900 2>$null | Out-Null
}
if (-not $NoStart) {
  & $adb shell am start -n "$pkg/.MainActivity" | Out-Null
  Start-Sleep 2
  # the ride service is not exported: press the app's own Start ride button
  & $adb shell uiautomator dump /sdcard/ui.xml | Out-Null
  $ui = (& $adb shell cat /sdcard/ui.xml) -join ''
  $m = [regex]::Match($ui, 'text="START RIDE"[^>]*bounds="\[(\d+),(\d+)\]\[(\d+),(\d+)\]"')
  if (-not $m.Success) { $m = [regex]::Match($ui, 'text="Start ride"[^>]*bounds="\[(\d+),(\d+)\]\[(\d+),(\d+)\]"') }
  if ($m.Success) {
    $x = ([int]$m.Groups[1].Value + [int]$m.Groups[3].Value) / 2; $y = ([int]$m.Groups[2].Value + [int]$m.Groups[4].Value) / 2
    & $adb shell input tap $x $y
  } else { "Start ride button not found (ride already running?)" }
}
Start-Sleep $Wait
# PowerShell pipes mangle binary output, so save on the device and pull the file
& $adb shell screencap -p /sdcard/rs.png
& $adb pull /sdcard/rs.png $Out | Out-Null
"saved $Out"
