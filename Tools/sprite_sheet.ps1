# Contact sheet of sprites, nearest-neighbour scaled, on a grey checker. usage: sprite_sheet.ps1 -Dir out -Out sheet.png -Scale 3 [-Filter "prop_*"]
param([string]$Dir, [string]$Out, [int]$Scale = 3, [string]$Filter = "*.png", [int]$Width = 1800)
Add-Type -AssemblyName System.Drawing
$files = Get-ChildItem $Dir -Filter $Filter | Sort-Object Name
$imgs = $files | ForEach-Object { [System.Drawing.Image]::FromFile($_.FullName) }
$x = 8; $y = 8; $rowH = 0; $places = @()
foreach ($im in $imgs) {
    $w = $im.Width * $Scale; $h = $im.Height * $Scale
    if ($x + $w + 8 -gt $Width) { $x = 8; $y += $rowH + 22; $rowH = 0 }
    $places += ,@($x, $y, $w, $h); $x += $w + 12; if ($h -gt $rowH) { $rowH = $h }
}
$H = $y + $rowH + 30
$bmp = New-Object System.Drawing.Bitmap $Width, $H
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.Clear([System.Drawing.Color]::FromArgb(118, 124, 112))
$g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::NearestNeighbor
$g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::Half
$font = New-Object System.Drawing.Font "Arial", 9
for ($i = 0; $i -lt $imgs.Count; $i++) {
    $p = $places[$i]
    $g.DrawImage($imgs[$i], $p[0], $p[1], $p[2], $p[3])
    $g.DrawString($files[$i].BaseName, $font, [System.Drawing.Brushes]::Black, $p[0], $p[1] + $p[3] + 2)
}
$g.Dispose(); $imgs | ForEach-Object { $_.Dispose() }
$bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
"$($files.Count) sprites -> $Out"
