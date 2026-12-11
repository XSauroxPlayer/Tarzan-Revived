# Builds the playable release: the game folder from the two original disc images (it\ the Italian edition, en\ the
# English one) plus the launcher Tarzan.exe, our winmm.dll in each edition, settings and readme.
# Usage: powershell -ExecutionPolicy Bypass -File tools/make_dist.ps1 [-It "path\to\Tarzan.nrg"] [-En "path\to\TARZANAG.cue"]
#        [-NoTextures]
# The upscaled textures come from game\textures (tools\collect_textures.ps1, then tools\upscale_textures.py): the build
# stops if there are none, unless -NoTextures.
# Writes dist\Tarzan\ and dist\Tarzan-Revived.zip. Needs Python 3, ffmpeg, 7-Zip and Visual Studio 2022 (C++).
param([string]$It = "", [string]$En = "", [switch]$NoTextures)
$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $PSScriptRoot
$dist = Join-Path $root "dist"
$game = Join-Path $dist "Tarzan"
$zip = Join-Path $dist "Tarzan-Revived.zip"
$sevenZip = "$env:ProgramFiles\7-Zip\7z.exe"
if (-not (Test-Path $sevenZip)) { throw "7-Zip not found: $sevenZip" }

& (Join-Path $root "build.bat")
if ($LASTEXITCODE) { throw "build failed" }

Remove-Item $dist -Recurse -Force -ErrorAction SilentlyContinue
$imageArgs = @()
if ($It) { $imageArgs += "--it", $It }
if ($En) { $imageArgs += "--en", $En }
python (Join-Path $root "tools\build.py") @imageArgs --out $game
if ($LASTEXITCODE) { throw "tools\build.py failed" }

foreach ($lang in "it", "en") { Copy-Item (Join-Path $root "wrapper\build\winmm\Release\winmm.dll") (Join-Path $game $lang) }
Copy-Item (Join-Path $root "wrapper\build\launcher\Release\Tarzan.exe") $game
Copy-Item (Join-Path $root "wrapper\TarzanRevived.ini") $game
Copy-Item (Join-Path $root "docs\README-Revived.txt") $game
$textures = Join-Path $root "game\textures"
if (-not $NoTextures) {
    if (-not (Get-ChildItem $textures -Filter *.png -ErrorAction SilentlyContinue)) {
        throw "no upscaled textures in $textures (tools\collect_textures.ps1, tools\upscale_textures.py) or -NoTextures"
    }
    Copy-Item $textures (Join-Path $game "textures") -Recurse
}

# The release must be complete: everything the game reads, from the disc and from us.
$required = @("Tarzan.exe", "TarzanRevived.ini", "README-Revived.txt")
foreach ($lang in "it", "en") {
    $required += "TARZAN.EXE", "TARZAN.CFG", "TARZAN.FSD", "TARZAN.HLP", "winmm.dll", "data\blank.ecm", "data\disney.ecm",
                 "data\eurocom.ecm", "data\clipinto.ecm" | ForEach-Object { "$lang\$_" }
    if ((Get-ChildItem (Join-Path $game "$lang\data\*.ecm")).Count -ne 36) { throw "the 36 films are not all in $game\$lang\data" }
}
$required += 2..21 | ForEach-Object { "music\track{0:d2}.ogg" -f $_ }
$missing = $required | Where-Object { -not (Test-Path (Join-Path $game $_)) }
if ($missing) { throw "missing in ${game}: $($missing -join ', ')" }

& $sevenZip a -tzip -mx=7 $zip $game | Out-Null
if ($LASTEXITCODE) { throw "zip failed" }
Write-Output "$zip ($([math]::Round((Get-Item $zip).Length / 1MB)) MB)"
