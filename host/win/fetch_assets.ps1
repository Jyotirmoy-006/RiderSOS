# Download the CC0 assets used by the 3D scene (Poly Haven) and the three.js HDR loader.
#   powershell -File host\win\fetch_assets.ps1
# SPDX-License-Identifier: MIT
$ProgressPreference = 'SilentlyContinue'
$web = Resolve-Path "$PSScriptRoot\..\..\web"
$w = Join-Path $web 'assets'
New-Item -ItemType Directory -Force $w | Out-Null
$ph = 'https://dl.polyhaven.org/file/ph-assets'
$d = [ordered]@{
    'sky_2k.hdr'        = "$ph/HDRIs/hdr/2k/kloppenheim_02_2k.hdr"
    'asphalt_diff.jpg'  = "$ph/Textures/jpg/1k/asphalt_02/asphalt_02_diff_1k.jpg"
    'asphalt_nor.jpg'   = "$ph/Textures/jpg/1k/asphalt_02/asphalt_02_nor_gl_1k.jpg"
    'asphalt_rough.jpg' = "$ph/Textures/jpg/1k/asphalt_02/asphalt_02_rough_1k.jpg"
    'grass_diff.jpg'    = "$ph/Textures/jpg/1k/aerial_grass_rock/aerial_grass_rock_diff_1k.jpg"
    'pave_diff.jpg'     = "$ph/Textures/jpg/1k/concrete_pavement/concrete_pavement_diff_1k.jpg"
}
foreach ($k in $d.Keys) {
    if (-not (Test-Path "$w\$k")) { Invoke-WebRequest $d[$k] -OutFile "$w\$k" -UseBasicParsing }
}
if (-not (Test-Path "$web\RGBELoader.js")) {
    Invoke-WebRequest https://unpkg.com/three@0.170.0/examples/jsm/loaders/RGBELoader.js -OutFile "$web\RGBELoader.js" -UseBasicParsing
}
@"
Poly Haven assets, CC0 1.0 (https://polyhaven.com/license)
  sky_2k.hdr        Kloppenheim 02 HDRI   https://polyhaven.com/a/kloppenheim_02
  asphalt_*.jpg     Asphalt 02            https://polyhaven.com/a/asphalt_02
  grass_diff.jpg    Aerial Grass Rock     https://polyhaven.com/a/aerial_grass_rock
  pave_diff.jpg     Concrete Pavement     https://polyhaven.com/a/concrete_pavement
three.js RGBELoader (MIT, see ../THREE-LICENSE.txt)
"@ | Set-Content "$w\CREDITS.txt"
Get-ChildItem $w | Select-Object Name, Length
