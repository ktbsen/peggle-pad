# Crops a screenshot (pixel exact, optional integer zoom without smoothing): crop.ps1 in.png out.png x y w h [zoom]
param([string]$in, [string]$out, [int]$x, [int]$y, [int]$w, [int]$h, [int]$zoom = 1)
Add-Type -AssemblyName System.Drawing
$src = [System.Drawing.Bitmap]::FromFile((Resolve-Path $in))
$dst = New-Object System.Drawing.Bitmap ($w * $zoom), ($h * $zoom)
$g = [System.Drawing.Graphics]::FromImage($dst)
$g.InterpolationMode = 'NearestNeighbor'; $g.PixelOffsetMode = 'Half'
$g.DrawImage($src, (New-Object System.Drawing.Rectangle 0, 0, ($w * $zoom), ($h * $zoom)), (New-Object System.Drawing.Rectangle $x, $y, $w, $h), 'Pixel')
$g.Dispose(); $src.Dispose(); $dst.Save($out, [System.Drawing.Imaging.ImageFormat]::Png); $dst.Dispose()
