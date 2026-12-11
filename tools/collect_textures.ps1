# Saves the texture pages of every level that are not made of the textures of the game's data (loading screens,
# menus): plays each step of the game's level list (TZW_START_LEVEL 0..24: the 13 levels on the even steps, the bonus
# levels on the odd ones) on a hidden desktop, muted, with TZW_DUMP_TEXTURES, so that game\textures_dump gets every
# page the game loads. Tarzan runs right, jumping, with a few climbs. Then: python tools\upscale_textures.py
# Usage: powershell -File tools/collect_textures.ps1 [-From 0] [-To 24] [-Seconds 60] [-BonusSeconds 60]
param([int]$From = 0, [int]$To = 24, [int]$Seconds = 60, [int]$BonusSeconds = 60)
$root = Split-Path -Parent $PSScriptRoot
$dump = Join-Path $root "game\textures_dump"

function Get-Keys([int]$seconds) {
    # skip the logos, New Game, through the story and loading screens (level on screen at about 38 s)
    $k = @("6:Esc", "9:Esc", "12:Esc", "22:Return", "25:Return", "28:Return", "31:Return", "34:Return")
    for ($t = 40; $t -lt $seconds - 6; $t += 6) {
        $hold = if ((($t - 40) / 6) % 5 -eq 4) { "Up" } else { "Right" }   # every fifth block climbs
        $k += "$t`:$hold+5900"
        foreach ($j in 1, 2.5, 4) { $k += "$($t + $j):Ctrl+300" }
    }
    $k -join " "
}

foreach ($step in $From..$To) {
    $secs = if ($step % 2) { $BonusSeconds } else { $Seconds }
    $before = (Get-ChildItem $dump -ErrorAction SilentlyContinue).Count
    & (Join-Path $PSScriptRoot "run_test.ps1") -Seconds $secs -ShotsEvery 30 -LogLevel 1 -Keys (Get-Keys $secs) `
        -Extra @{ TZW_DUMP_TEXTURES = "1"; TZW_START_LEVEL = "$step" } | Out-Null
    $after = (Get-ChildItem $dump -ErrorAction SilentlyContinue).Count
    "step $step`: $($after - $before) new pages ($after in all)"
}
