# Takes a series of screenshots of the game's picture (the 4:3 part, or the whole window with -full) to see
# animations: burst.ps1 -name prefix [-n 12] [-ms 100] [-w 800] [-pad steps...] [-delay sec]
# -pad: virtual pad steps (vpad.py) run in the background; the shots start -delay seconds after them.
param([string]$name = 'burst', [int]$n = 12, [int]$ms = 100, [int]$w = 800, [switch]$full, [string[]]$pad, [double]$delay = 0)
$sp = $PSScriptRoot; $root = Resolve-Path "$PSScriptRoot\..\.."; $py = "$root\.venv\Scripts\python.exe"
$out = "$root\build\test"; New-Item -ItemType Directory -Force $out | Out-Null
Add-Type -Path "$sp\U.cs" -ReferencedAssemblies System.Drawing; [void][U]::SetProcessDPIAware()
$h = [U]::FindWindowW("MainWindow", [NullString]::Value)
if ([U]::GetForegroundWindow() -ne $h) { [void][U]::SetForegroundWindow($h); Start-Sleep -Milliseconds 400 }
$bg = $null
if ($pad) { $bg = Start-Process $py -ArgumentList (@("$sp\vpad.py") + $pad) -NoNewWindow -PassThru; Start-Sleep -Milliseconds ([int]($delay * 1000)) }
$r = New-Object U+RECT; [void][U]::GetWindowRect($h, [ref]$r)
$ww = $r.r - $r.l; $wh = $r.b - $r.t; $pw = [int]($wh * 4 / 3)
$x = if ($full) { $r.l } else { $r.l + [int](($ww - $pw) / 2) }; $cw = if ($full) { $ww } else { $pw }
$sw = [Diagnostics.Stopwatch]::StartNew()
for ($i = 0; $i -lt $n; $i++) {
    $t = $sw.ElapsedMilliseconds
    [U]::Shot(("$out\{0}_{1:d2}.png" -f $name, $i), $x, $r.t, $cw, $wh, $w)
    "{0:d2} {1} ms" -f $i, $t
    $left = ($i + 1) * $ms - $sw.ElapsedMilliseconds; if ($left -gt 0) { Start-Sleep -Milliseconds $left }
}
if ($bg) { $bg.WaitForExit() }
