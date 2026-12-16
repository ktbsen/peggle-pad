# Puts a series of screenshots side by side (a contact sheet) with their number in the corner:
#   sheet.ps1 -prefix ma -out build\test\ma_sheet.png [-cols 4] [-w 400] [-from 0] [-to 99]
param([string]$prefix, [string]$out, [int]$cols = 4, [int]$w = 400, [int]$from = 0, [int]$to = 99)
Add-Type -AssemblyName System.Drawing
$root = Resolve-Path "$PSScriptRoot\..\.."
$files = Get-ChildItem "$root\build\test\$($prefix)_*.png" | Where-Object { $_.Name -match "^$([regex]::Escape($prefix))_(\d+)\.png$" -and [int]$matches[1] -ge $from -and [int]$matches[1] -le $to } | Sort-Object Name
if (-not $files) { throw "no files" }
$first = [System.Drawing.Image]::FromFile($files[0].FullName); $h = [int]($first.Height * $w / $first.Width); $first.Dispose()
$rows = [math]::Ceiling($files.Count / $cols)
$bmp = New-Object System.Drawing.Bitmap ($cols * $w), ($rows * $h)
$g = [System.Drawing.Graphics]::FromImage($bmp); $g.InterpolationMode = 'HighQualityBicubic'
$font = New-Object System.Drawing.Font 'Segoe UI', 12, ([System.Drawing.FontStyle]::Bold)
for ($i = 0; $i -lt $files.Count; $i++) {
    $img = [System.Drawing.Image]::FromFile($files[$i].FullName)
    $x = ($i % $cols) * $w; $y = [math]::Floor($i / $cols) * $h
    $g.DrawImage($img, $x, $y, $w, $h); $img.Dispose()
    $g.FillRectangle([System.Drawing.Brushes]::Black, $x, $y, 34, 22)
    $g.DrawString(($files[$i].BaseName -replace '.*_', ''), $font, [System.Drawing.Brushes]::White, $x + 2, $y + 1)
}
$g.Dispose(); $bmp.Save((Join-Path $root $out), [System.Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
