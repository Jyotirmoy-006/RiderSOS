# Build the public demo site (site/) from the unit console + a recorded session
# (record it first with: bash host/wsl/record_demo.sh). Deploy: vercel deploy site --prod
# SPDX-License-Identifier: MIT
$repo = Resolve-Path "$PSScriptRoot\..\.."
$src = [IO.File]::ReadAllText("$repo\web\index.html", [Text.Encoding]::UTF8)
$out = $src.Replace("<title>", "<script>window.RIDERSOS_DEMO = 1;</script>`n<title>")
New-Item -ItemType Directory -Force "$repo\site\img" | Out-Null
[IO.File]::WriteAllText("$repo\site\index.html", $out, (New-Object Text.UTF8Encoding($false)))
Copy-Item "$repo\docs\img\*.png" "$repo\site\img\" -Force
Copy-Item "$repo\web\assets" "$repo\site\" -Recurse -Force
Get-ChildItem "$repo\web\*.js" | ForEach-Object { Copy-Item $_.FullName "$repo\site\$($_.Name)" -Force }
foreach ($a in 'THREE-LICENSE.txt','barlow-condensed-600.woff2','barlow-condensed-800.woff2','BARLOW-OFL.txt') { Copy-Item "$repo\web\$a" "$repo\site\$a" -Force }
if (-not (Test-Path "$repo\site\demo\frames.jsonl")) { Write-Warning "site/demo/frames.jsonl missing - run host/wsl/record_demo.sh" }
"site built: $repo\site"
