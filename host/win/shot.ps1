# Screenshot the unit console with headless Edge (docs / README images).
#   powershell -File host\win\shot.ps1 -Tab live -Out docs\img\live.png [-Frames 40]
# SPDX-License-Identifier: MIT
param([string]$Tab = "live", [string]$Out = "shot.png", [int]$Frames = 40, [int]$W = 1600, [int]$H = 1000, [string]$Extra = "")
$edge = @("C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe", "C:\Program Files\Microsoft\Edge\Application\msedge.exe") |
    Where-Object { Test-Path $_ } | Select-Object -First 1
$prof = Join-Path $env:TEMP "ridersos-edge"
$full = [IO.Path]::GetFullPath($Out)
New-Item -ItemType Directory -Force (Split-Path $full) | Out-Null
$url = "http://localhost:8090/?tab=$Tab&shot=$Frames$Extra"
$p = Start-Process -FilePath $edge -PassThru -WindowStyle Hidden -ArgumentList @(
    '--headless', '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist', '--no-first-run', '--hide-scrollbars', "--user-data-dir=$prof",
    "--window-size=$W,$H", "--virtual-time-budget=$([int]($Frames * 100 + 1500))", "--screenshot=$full", $url)
if (-not $p.WaitForExit(60000)) { $p.Kill() }
if (Test-Path $full) { "saved $full" } else { "no screenshot" }
