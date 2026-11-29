# Nearest-neighbour upscale (keeps hard pixel edges). usage: upscale.ps1 -In a.png -Out b.png -Scale 3
param([string]$In, [string]$Out, [int]$Scale = 3)
Add-Type -AssemblyName System.Drawing
$src = [System.Drawing.Image]::FromFile($In)
$dst = New-Object System.Drawing.Bitmap ($src.Width * $Scale), ($src.Height * $Scale)
$g = [System.Drawing.Graphics]::FromImage($dst)
$g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::NearestNeighbor
$g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::Half
$g.DrawImage($src, 0, 0, $dst.Width, $dst.Height)
$g.Dispose(); $src.Dispose(); $dst.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png); $dst.Dispose()
