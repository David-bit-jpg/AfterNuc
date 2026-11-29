# Post-processes every <name>_c.png / <name>_m.png pair in a raw folder into finished sprites.
# usage: sprite_post.ps1 -Raw D:\...\Saved\Sprites\raw -Out D:\...\Saved\Sprites\out [-Levels 24]
param([string]$Raw, [string]$Out, [int]$Levels = 32, [int]$Style = 2, [int]$Flat = 0, [int]$Down = 1, [int]$Colors = 0, [int]$Rad = -1, [string]$Palette = "")
# House style D (defaults, chosen 11-29): 128 px/m, texture detail, 1 px edge in the object's own colour, 32 levels.
# Style A (32 px/m, black outline, shared palette) for reference: -Style 1 -Down 4 -Rad 1 -Palette palette_house.txt
# -Palette file.txt: snap every pixel to one shared palette (Tools/palette_house.txt).
# -Down N: N times coarser pixels than the bake (2 = 64 px/m, 4 = 32 px/m). -Colors/-Rad override palette size and smoothing.
# -Flat 1 (house style): edge-preserving smoothing + a small palette shared by every direction/frame/variant of one object.
Add-Type -AssemblyName System.Drawing
Add-Type -Path (Join-Path $PSScriptRoot "SpritePost.cs") -ReferencedAssemblies System.Drawing
New-Item -ItemType Directory -Force $Out | Out-Null
$n = 0
[SpritePost]::ResetPalettes()
[SpritePost]::LoadGlobalPalette($(if ($Palette) { $Palette } else { $null }))
Get-ChildItem $Raw -Filter "*_c.png" | ForEach-Object {
    $base = $_.Name.Substring(0, $_.Name.Length - 6)
    $mask = Join-Path $Raw ($base + "_m.png")
    $piv = Get-Content (Join-Path $Raw ($base + "_p.txt"))
    $parts = $piv.Split(" ")
    $ol = if ($base.StartsWith("floor_")) { 0 } elseif ($base -match "^(wall_|fence|hedge_)") { $(if ($Style -eq 1) { 4 } elseif ($Style -ge 2) { 3 } else { $Style }) } else { $Style }
    # Palette key = the object without its direction / frame / variant suffix; smoothing radius and palette size per kind.
    $key = $base; $rad = 2; $cols = 18
    if ($base -match "^floor_([a-z]+)_\d+$") { $key = "floor_" + $Matches[1]; $rad = 3; $cols = 10 }
    elseif ($base -match "^wall_([a-z]+)_") { $key = "wall_" + $Matches[1]; $rad = 1; $cols = 16 }
    elseif ($base -match "^roof_\d+x\d+_([a-z]+)_") { $key = "roof_" + $Matches[1]; $rad = 3; $cols = 12 }
    elseif ($base -match "^(char|haz|mut)_") { $key = $Matches[1]; $rad = 1; $cols = 20 }
    elseif ($base -match "^(.+)_\d$") { $key = $Matches[1] }
    if ($Flat -eq 0) { $rad = 0; $cols = 0 }
    if ($Colors -gt 0) { $cols = $Colors }
    if ($Rad -ge 0) { $rad = $Rad }
    [SpritePost]::Cover = $(if ($base -match "^prop_(grass|weeds|tree|fern|shrub)") { 0.28 } else { 0.5 }); [SpritePost]::SS = $Down * $(if ($parts.Count -ge 9) { [int]$parts[8] } else { 1 }); [SpritePost]::SmoothRadius = $rad; [SpritePost]::Colors = $cols; [SpritePost]::PaletteKey = $key
    $r = [SpritePost]::Process($_.FullName, $mask, (Join-Path $Out ($base + ".png")), [int][Math]::Floor([int]$parts[0] / $Down), [int][Math]::Floor([int]$parts[1] / $Down), $Levels, $ol)
    if ($parts.Count -ge 8) { Add-Content (Join-Path $Out ($base + ".txt")) (" " + ($parts[2..7] -join " ")) -NoNewline }
    $n++
}
"processed $n sprites"
