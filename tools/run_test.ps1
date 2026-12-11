# Runs TARZAN.EXE from game\it\ (or game\en\ with -Lang en) on a hidden desktop of its own (tools/deskrun.c): nothing appears on the user's screen
# and the real mouse and keyboard are untouched (the game sees only the scripted keys of -Keys).
# Our winmm.dll saves the frames it shows to game\shots every -ShotsEvery seconds (TZW_SHOTS); the log is
# game\TarzanRevived_log.txt, printed at the end.
# Usage: powershell -File tools/run_test.ps1 [-Seconds 40] [-ShotsEvery 2] [-LogLevel 2]
#        [-Keys "8:Return 12:Down 13:Return"] [-Ini "display.render_scale=1"] [-Extra @{TZW_DUMP_FRAME="300"}]
#        [-WinShots 5]   (PrintWindow captures of the game's windows every 5 s, in scratch\test)
#        [-Lang en]      (the English edition)
#        [-KeepCfg]      (keep game\<lang>\TARZAN.CFG and what the test leaves in it; by default each test starts from the
#                         disc's, as a first run, and the player's comes back afterwards)
param([int]$Seconds = 40, [int]$ShotsEvery = 2, [int]$LogLevel = 2, [string]$Keys = "", [string]$Ini = "",
      [hashtable]$Extra = @{}, [int]$WinShots = 0, [switch]$KeepCfg, [switch]$Sound, [ValidateSet("it", "en")][string]$Lang = "it")

$root = Split-Path -Parent $PSScriptRoot
$game = Join-Path $root "game"
$deskrun = Join-Path $root "wrapper\build\Release\deskrun.exe"
$out = Join-Path $root "scratch\test"
New-Item -ItemType Directory -Force $out | Out-Null
if (Get-Process TARZAN -ErrorAction SilentlyContinue) { Write-Error "TARZAN.EXE is already running"; exit 1 }

# the player's TARZAN.CFG (saves, settings) comes back after the test: a test ended by force leaves the "last run
# was interrupted" mark, and the next normal start would show the game's recovery screen in a tiny window
# (the disc's TARZAN.CFG of each edition: extracted from the Italian disc, scratch\en from the English one)
$cfgPath = Join-Path $game "$Lang\TARZAN.CFG"
$cfgBackup = Join-Path $out "TARZAN.CFG.player.$Lang"
$cfgDisc = Join-Path $root @{ it = "extracted\DATA\TARZAN.CFG"; en = "scratch\en\TARZAN.CFG" }[$Lang]
Copy-Item $cfgPath $cfgBackup -Force
if (-not $KeepCfg) { Copy-Item $cfgDisc $cfgPath -Force }
Remove-Item (Join-Path $game "shots\*") -ErrorAction SilentlyContinue
$env:TZW_LOG_LEVEL = $LogLevel
$env:TZW_SHOTS = $ShotsEvery
# silent unless -Sound: the user works on this PC while the tests run
$env:TZW_MUTE = if ($Sound) { "0" } else { "1" }
# a test with no keys must not read the real keyboard either: a key nobody presses
$env:TZW_TEST_KEYS = if ($Keys) { $Keys } else { "9999:F12" }
foreach ($k in $Extra.Keys) { Set-Item "env:$k" $Extra[$k] }

$iniPath = Join-Path $game "TarzanRevived.ini"
$iniBackup = Get-Content $iniPath -Raw
# the game on the hidden desktop must never hold the user's cursor (ClipCursor is session-wide)
$Ini = "mouse.capture=off;$Ini"
foreach ($set in ($Ini -split ';' | Where-Object { $_ })) {
    # "section.key=value"
    $sk, $value = $set -split '=', 2
    $section, $key = $sk -split '\.', 2
    $lines = Get-Content $iniPath
    $in = $false; $done = $false
    $lines = foreach ($l in $lines) {
        if ($l -match '^\[(.+)\]') { $in = $matches[1] -eq $section }
        if ($in -and -not $done -and $l -match "^$key=") { "$key=$value"; $done = $true } else { $l }
    }
    Set-Content $iniPath $lines
}

Remove-Item (Join-Path $out "win_*.bmp") -ErrorAction SilentlyContinue
& $deskrun $Seconds $WinShots $out (Join-Path $game "$Lang\TARZAN.EXE")
"exit code $LASTEXITCODE"
Set-Content $iniPath $iniBackup -NoNewline
if (-not $KeepCfg) { Copy-Item $cfgBackup $cfgPath -Force }
foreach ($k in $Extra.Keys) { Remove-Item "env:$k" }
"--- TarzanRevived_log.txt"
Get-Content (Join-Path $game "TarzanRevived_log.txt") -Tail 80
"--- shots"
Get-ChildItem (Join-Path $game "shots") -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Name
