# Test with the game in a background window (menus only: the game pauses gameplay without real focus).
# Posts a fake activation, then works like f.ps1. Screenshots go to build\test\<shot>.png.
param([string]$shot, [string[]]$pad, [switch]$tree, [int]$w = 900)
$sp = $PSScriptRoot; $root = Resolve-Path "$PSScriptRoot\..\.."; $py = "$root\.venv\Scripts\python.exe"
$out = "$root\build\test"; New-Item -ItemType Directory -Force $out | Out-Null
Add-Type -Path "$sp\U.cs" -ReferencedAssemblies System.Drawing; [void][U]::SetProcessDPIAware()
$h = [U]::FindWindowW("MainWindow", [NullString]::Value)
[void][U]::PostMessage($h, 0x1C, [IntPtr]1, [IntPtr]0); [void][U]::PostMessage($h, 0x06, [IntPtr]1, [IntPtr]0); [void][U]::PostMessage($h, 0x07, [IntPtr]0, [IntPtr]0)
if ($pad) { & $py "$sp\vpad.py" @pad }
$r = New-Object U+RECT; [void][U]::GetWindowRect($h,[ref]$r)
if ($tree) { & $py "$sp\tree.py" }
if ($shot) { [U]::Shot("$out\$shot.png", $r.l, $r.t, $r.r-$r.l, $r.b-$r.t, $w) }
