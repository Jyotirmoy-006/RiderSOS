# Build the public demo site (site/) from the unit console + a recorded session
# (record it first with: bash host/wsl/record_demo.sh). Deploy: vercel deploy site --prod
# SPDX-License-Identifier: MIT
$repo = Resolve-Path "$PSScriptRoot\..\.."
$src = [IO.File]::ReadAllText("$repo\web\index.html", [Text.Encoding]::UTF8)
$out = $src.Replace("<title>", "<script>window.RIDERSOS_DEMO = 1;</script>`n<title>")
New-Item -ItemType Directory -Force "$repo\site\img" | Out-Null
[IO.File]::WriteAllText("$repo\site\index.html", $out, (New-Object Text.UTF8Encoding($false)))
Copy-Item "$repo\docs\img\*.png" "$repo\site\img\" -Force
if (-not (Test-Path "$repo\site\demo\frames.jsonl")) { Write-Warning "site/demo/frames.jsonl missing - run host/wsl/record_demo.sh" }
"site built: $repo\site"
