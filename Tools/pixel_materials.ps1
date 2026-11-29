# Puts the pixel tiles (Art\PixelTex\tiles) on the 3D prototype's models.
#   pixel_materials.ps1            rebuild tiles from recipes (hand-edited tiles are kept), map + tint, import, apply
#   pixel_materials.ps1 -NoBuild   only re-import the PNGs (after painting them yourself) and re-apply
param([switch]$NoBuild)
$ErrorActionPreference = "Stop"
$tools = $PSScriptRoot
$py = "D:\SD\venv\Scripts\python.exe"
if (-not $NoBuild) { & $py -I (Join-Path $tools "pixelart\build_tiles.py") }
python (Join-Path $tools "ue_exec.py") "PXM_STEP = 'scan'; exec(open(r'D:/GameDev/UE5Game/Tools/pixel_materials.py', encoding='utf-8').read())"
& $py -I (Join-Path $tools "pixel_tints.py")
python (Join-Path $tools "ue_exec.py") "PXM_STEP = 'apply'; exec(open(r'D:/GameDev/UE5Game/Tools/pixel_materials.py', encoding='utf-8').read())"
