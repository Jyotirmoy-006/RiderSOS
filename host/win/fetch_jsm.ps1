# Fetch the three.js r170 example modules the console uses (MIT) into web/, flattened:
# their relative imports are rewritten to ./<file>.js so webd can serve them from the root.
# SPDX-License-Identifier: MIT
$ProgressPreference = "SilentlyContinue"
$repo = Resolve-Path "$PSScriptRoot\..\.."
$base = "https://unpkg.com/three@0.170.0/examples/jsm"
$files = @(
  'loaders/GLTFLoader.js', 'utils/BufferGeometryUtils.js',
  'postprocessing/EffectComposer.js', 'postprocessing/RenderPass.js', 'postprocessing/ShaderPass.js',
  'postprocessing/MaskPass.js', 'postprocessing/Pass.js', 'postprocessing/UnrealBloomPass.js',
  'postprocessing/OutputPass.js', 'shaders/CopyShader.js', 'shaders/LuminosityHighPassShader.js',
  'shaders/OutputShader.js'
)
foreach ($f in $files) {
  $name = Split-Path $f -Leaf
  $src = (Invoke-WebRequest -UseBasicParsing "$base/$f" -TimeoutSec 60).Content
  if ($src -is [byte[]]) { $src = [Text.Encoding]::UTF8.GetString($src) }
  $src = [regex]::Replace($src, "from\s+'\.{1,2}/(?:[a-z]+/)?([A-Za-z]+\.js)'", "from './`$1'")
  [IO.File]::WriteAllText("$repo\web\$name", $src, (New-Object Text.UTF8Encoding($false)))
  "$name  $($src.Length) bytes"
}
