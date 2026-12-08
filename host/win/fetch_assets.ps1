# Download the assets used by the 3D scene:
#   Poly Haven sky and textures (CC0) and vinish.dev models (CC BY 4.0, credited in CREDITS.txt).
#   powershell -File host\win\fetch_assets.ps1
# SPDX-License-Identifier: MIT
$ProgressPreference = 'SilentlyContinue'
$web = Resolve-Path "$PSScriptRoot\..\..\web"
$w = Join-Path $web 'assets'
New-Item -ItemType Directory -Force $w | Out-Null
$ph = 'https://dl.polyhaven.org/file/ph-assets'
$vd = 'https://models.vinish.dev'
$d = [ordered]@{
    'sky_day_2k.hdr'    = "$ph/HDRIs/hdr/2k/kloofendal_48d_partly_cloudy_puresky_2k.hdr"
    'asphalt_diff.jpg'  = "$ph/Textures/jpg/1k/asphalt_02/asphalt_02_diff_1k.jpg"
    'asphalt_nor.jpg'   = "$ph/Textures/jpg/1k/asphalt_02/asphalt_02_nor_gl_1k.jpg"
    'asphalt_rough.jpg' = "$ph/Textures/jpg/1k/asphalt_02/asphalt_02_rough_1k.jpg"
    'grass_diff.jpg'    = "$ph/Textures/jpg/1k/aerial_grass_rock/aerial_grass_rock_diff_1k.jpg"
    'pave_diff.jpg'     = "$ph/Textures/jpg/1k/concrete_pavement/concrete_pavement_diff_1k.jpg"
    'bike_street.glb'   = "$vd/motorcycles/street-motorcycle.glb"
    'rider_man.glb'     = "$vd/people/casual-man.glb"
    'bld_apart1.glb'    = "$vd/city-kit/apartment-block-01.glb"
    'bld_apart2.glb'    = "$vd/city-kit/apartment-block-02.glb"
    'streetlight.glb'   = "$vd/city-kit/street-light.glb"
    'signal.glb'        = "$vd/city-kit/traffic-signal.glb"
    'hydrant.glb'       = "$vd/city-kit/fire-hydrant.glb"
    'bin.glb'           = "$vd/street/litter-bin.glb"
    'busstop.glb'       = "$vd/street/bus-stop.glb"
    'bollard.glb'       = "$vd/street/street-bollard.glb"
    'tree_oak.glb'      = "$vd/trees/oak-tree.glb"
    'tree_young.glb'    = "$vd/trees/young-staked-tree.glb"
    'bush.glb'          = "$vd/trees/round-bush.glb"
}
foreach ($k in $d.Keys) {
    if (-not (Test-Path "$w\$k")) { Invoke-WebRequest $d[$k] -OutFile "$w\$k" -UseBasicParsing -TimeoutSec 120 }
}
if (-not (Test-Path "$web\RGBELoader.js")) {
    Invoke-WebRequest https://unpkg.com/three@0.170.0/examples/jsm/loaders/RGBELoader.js -OutFile "$web\RGBELoader.js" -UseBasicParsing
}
@"
Poly Haven assets, CC0 1.0 (https://polyhaven.com/license)
  sky_day_2k.hdr    Kloofendal 48d Partly Cloudy (Pure Sky)  https://polyhaven.com/a/kloofendal_48d_partly_cloudy_puresky
  asphalt_*.jpg     Asphalt 02            https://polyhaven.com/a/asphalt_02
  grass_diff.jpg    Aerial Grass Rock     https://polyhaven.com/a/aerial_grass_rock
  pave_diff.jpg     Concrete Pavement     https://polyhaven.com/a/concrete_pavement

3D models by vinish.dev (https://vinish.dev/free-3d-models/), CC BY 4.0
(https://creativecommons.org/licenses/by/4.0/). Materials recoloured at run time
(rider's clothing, helmet added); geometry unchanged.
  bike_street.glb   "Street Motorcycle"
  rider_man.glb     "Casual Man"
  bld_apart1.glb    "Apartment Block 01"
  bld_apart2.glb    "Apartment Block 02"
  streetlight.glb   "Street Light"
  signal.glb        "Traffic Signal"
  hydrant.glb       "Fire Hydrant"
  bin.glb           "Litter Bin"
  busstop.glb       "Bus Stop"
  bollard.glb       "Street Bollard"
  tree_oak.glb      "Oak Tree"
  tree_young.glb    "Young Staked Tree"
  bush.glb          "Round Bush"

three.js RGBELoader, GLTFLoader and post-processing modules (MIT, see ../THREE-LICENSE.txt)
"@ | Set-Content "$w\CREDITS.txt"
Get-ChildItem $w | Select-Object Name, Length
